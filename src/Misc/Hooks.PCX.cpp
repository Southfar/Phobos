#include <Ext/Rules/Body.h>
#include <Ext/SWType/Body.h>
#include <SidebarClass.h>
#include <FileSystem.h>
#include <FileFormats/SHP.h>
#include <Ext/TechnoType/Body.h>
#include <Utilities/RasterImage.h>
#include <Utilities/Debug.h>
#include <CCFileClass.h>
#include <Drawing.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <map>
#include <string>
#include <vector>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace
{
	struct RasterData
	{
		UINT Width = 0;
		UINT Height = 0;
		std::vector<BYTE> RGBA;
	};

	struct COMScope
	{
		HRESULT Result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
		~COMScope() { if (SUCCEEDED(Result)) CoUninitialize(); }
	};

	bool DecodeRaster(const char* name, RasterData& out)
	{
		CCFileClass file(name);
		if (!file.Exists() || !file.Open(FileAccessMode::Read))
			return false;
		const int length = file.GetFileSize();
		if (length <= 0 || length > 16 * 1024 * 1024)
		{
			file.Close();
			return false;
		}
		std::vector<BYTE> bytes(length);
		const int read = file.ReadBytes(bytes.data(), length);
		file.Close();
		if (read != length)
			return false;

		COMScope com;
		if (FAILED(com.Result) && com.Result != RPC_E_CHANGED_MODE)
			return false;
		using Microsoft::WRL::ComPtr;
		ComPtr<IWICImagingFactory> factory;
		ComPtr<IWICStream> stream;
		ComPtr<IWICBitmapDecoder> decoder;
		ComPtr<IWICBitmapFrameDecode> frame;
		ComPtr<IWICFormatConverter> converter;
		if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
			IID_PPV_ARGS(factory.GetAddressOf()))) ||
			FAILED(factory->CreateStream(stream.GetAddressOf())) ||
			FAILED(stream->InitializeFromMemory(bytes.data(), static_cast<DWORD>(bytes.size()))) ||
			FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, decoder.GetAddressOf())) ||
			FAILED(decoder->GetFrame(0, frame.GetAddressOf())))
			return false;

		UINT width = 0, height = 0;
		if (FAILED(frame->GetSize(&width, &height)) || !width || !height ||
			width > 2048 || height > 2048 ||
			FAILED(factory->CreateFormatConverter(converter.GetAddressOf())) ||
			FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA,
				WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
			return false;

		std::vector<BYTE> pixels(static_cast<size_t>(width) * height * 4);
		if (FAILED(converter->CopyPixels(nullptr, width * 4,
			static_cast<UINT>(pixels.size()), pixels.data())))
			return false;
		out.Width = width;
		out.Height = height;
		out.RGBA = std::move(pixels);
		return true;
	}


	SHPStruct* LoadIconSHP(const char* name)
	{
		if (!name || !*name || !_stricmp(name,"none") || !_stricmp(name,"<none>"))
			return nullptr;
		std::string filename(name);
		const auto ext=filename.find_last_of('.');
		const auto slash=filename.find_last_of("/\\");
		if (ext==std::string::npos || (slash!=std::string::npos && ext<slash))
			filename+=".shp";
		else if (_stricmp(filename.c_str()+ext,".shp"))
			return nullptr;
		if (filename.size()>255)
			return nullptr;
		// FileSystem owns the native SHP cache; do not free or replace the type's legacy pointer.
		return FileSystem::LoadSHPFile(filename.c_str());
	}

	bool DecodeIconSHP(const char* name, RasterData& out)
	{
		auto shape=LoadIconSHP(name);
		auto data=shape ? shape->GetData() : nullptr;
		auto palette=FileSystem::CAMEO_PAL;
		if (!data || !palette || data->Frames<1 ||
			data->Width<=0 || data->Height<=0 || data->Width>2048 || data->Height>2048)
			return false;

		const int width=data->Width, height=data->Height;
		// Two isolated renders distinguish transparent pixels from opaque black
		// without ever modifying the live sidebar during resource decoding.
		BSurface scratch(width,height);
		if (scratch.GetBytesPerPixel()!=2)
			return false;
		std::vector<WORD> first(static_cast<size_t>(width)*height);
		std::vector<BYTE> rgba(first.size()*4);
		for (int pass=0; pass<2; ++pass)
		{
			const int pitch=scratch.GetPitch()/sizeof(WORD);
			if (pitch<width) return false;
			auto pixels=static_cast<WORD*>(scratch.Lock(0,0));
			if (!pixels) return false;
			for (int y=0; y<height; ++y)
				std::fill_n(pixels+y*pitch,width,static_cast<WORD>(pass ? 0xFFFF : 0));
			scratch.Unlock();
			Point2D pos{0,0};
			auto bounds=scratch.GetRect();
			CC_Draw_Shape(&scratch,palette,shape,0,&pos,&bounds,BlitterFlags::bf_400,
				0,0,ZGradient::Ground,1000,0,nullptr,0,0,0);
			pixels=static_cast<WORD*>(scratch.Lock(0,0));
			if (!pixels) return false;
			for (int y=0; y<height; ++y)
				for (int x=0; x<width; ++x)
				{
					const size_t i=static_cast<size_t>(y)*width+x;
					const WORD value=pixels[y*pitch+x];
					if (!pass) first[i]=value;
					else if (first[i]==value)
					{
						auto dest=rgba.data()+i*4;
						Drawing::Int_To_RGB(value,dest[0],dest[1],dest[2]);
						dest[3]=255;
					}
				}
			scratch.Unlock();
		}
		out.Width=width;
		out.Height=height;
		out.RGBA=std::move(rgba);
		return true;
	}

	const RasterData* CachedRaster(const char* name)
	{
		static std::map<std::string, RasterData> cache;
		const auto result = cache.try_emplace(name);
		auto& data = result.first->second;
		if (result.second && !DecodeRaster(name, data))
			Debug::Log("[RasterImage] Could not decode %s\n", name);
		return data.RGBA.empty() ? nullptr : &data;
	}
}

RasterImage::View RasterImage::Pixels(const char* name)
{
	if (!IsSupported(name))
	{
		if (!name || !*name || !FileSystem::CAMEO_PAL)
			return {};
		static std::map<std::string, RasterData> cache;
		const auto entry=cache.try_emplace(name);
		auto& data=entry.first->second;
		if (entry.second && !DecodeIconSHP(name,data))
			Debug::Log("[RasterImage] Could not decode SHP overlay %s\n",name);
		return data.RGBA.empty() ? View{} : View{static_cast<int>(data.Width),static_cast<int>(data.Height),data.RGBA.data()};
	}
	if (IsPCX(name))
	{
		static std::map<std::string, RasterData> cache;
		const auto entry = cache.try_emplace(name);
		auto& data = entry.first->second;
		if (entry.second && PCX::Instance.LoadFile(name))
		{
			const auto source = PCX::Instance.GetSurface(name);
			if (source && source->Width > 0 && source->Height > 0 &&
				source->Width <= 2048 && source->Height <= 2048 && source->GetBytesPerPixel() == 2)
			{
				const int pitch = source->GetPitch() / sizeof(WORD);
				if (auto p = static_cast<WORD*>(source->Lock(0, 0)))
				{
					data.Width = source->Width;
					data.Height = source->Height;
					data.RGBA.resize(static_cast<size_t>(data.Width)*data.Height*4);
					for (UINT y=0; y<data.Height; ++y)
						for (UINT x=0; x<data.Width; ++x)
						{
							auto dest = data.RGBA.data() + (static_cast<size_t>(y)*data.Width+x)*4;
							Drawing::Int_To_RGB(p[y*pitch+x], dest[0], dest[1], dest[2]);
							dest[3]=255;
						}
					source->Unlock();
				}
			}
		}
		return data.RGBA.empty() ? View{} : View{static_cast<int>(data.Width), static_cast<int>(data.Height), data.RGBA.data()};
	}
	const auto data=CachedRaster(name);
	return data ? View{static_cast<int>(data->Width), static_cast<int>(data->Height), data->RGBA.data()} : View{};
}

bool RasterImage::Draw(const char* name, DSurface* surface, const RectangleStruct& dest)
{
	if (!IsSupported(name) || !surface || dest.Width <= 0 || dest.Height <= 0)
		return false;

	if (IsPCX(name))
	{
		if (!PCX::Instance.LoadFile(name))
			return false;
		const auto source = PCX::Instance.GetSurface(name);
		if (!source || source->Width != dest.Width || source->Height != dest.Height)
			return false;
		RectangleStruct bounds = dest;
		return PCX::Instance.BlitToSurface(&bounds, surface, source);
	}

	const auto data = CachedRaster(name);
	if (!data || data->Width != static_cast<UINT>(dest.Width) ||
		data->Height != static_cast<UINT>(dest.Height) || surface->GetBytesPerPixel() != 2)
		return false;
	const auto clip = Drawing::Intersect(dest, surface->GetRect());
	if (clip.Width <= 0 || clip.Height <= 0)
		return false;
	const int pitch = surface->GetPitch() / sizeof(WORD);
	auto pixels = static_cast<WORD*>(surface->Lock(clip.X, clip.Y));
	if (!pixels)
		return false;
	for (int y = 0; y < clip.Height; ++y)
	{
		WORD* target = pixels + y * pitch;
		const BYTE* source = data->RGBA.data() +
			(static_cast<size_t>(clip.Y - dest.Y + y) * data->Width + clip.X - dest.X) * 4;
		for (int x = 0; x < clip.Width; ++x, source += 4)
		{
			const int alpha = source[3];
			if (!alpha)
				continue;
			int red = source[0], green = source[1], blue = source[2];
			if (alpha != 255)
			{
				BYTE r, g, b;
				Drawing::Int_To_RGB(target[x], r, g, b);
				red = (red * alpha + r * (255 - alpha) + 127) / 255;
				green = (green * alpha + g * (255 - alpha) + 127) / 255;
				blue = (blue * alpha + b * (255 - alpha) + 127) / 255;
			}
			target[x] = static_cast<WORD>(Drawing::RGB_To_Int(red, green, blue));
		}
	}
	surface->Unlock();
	return true;
}

bool RasterImage::DrawIcon(const char* name, DSurface* surface, const RectangleStruct& dest, ConvertClass* palette)
{
	if (!name || !*name || !_stricmp(name,"none") || !_stricmp(name,"<none>") || !surface)
		return false;
	if (IsSupported(name))
		return Draw(name,surface,dest);
	auto shp=LoadIconSHP(name);
	if (!shp)
		return false;
	const auto data=shp->GetData();
	if (!data || data->Frames<1 || data->Width!=dest.Width || data->Height!=dest.Height)
		return false;
	// DrawSHP uses surface bounds, not the destination rectangle (as in the native sidebar).
	auto bounds=surface->GetRect();
	const auto visible=Drawing::Intersect(dest,bounds);
	if (visible.Width<=0 || visible.Height<=0)
		return false;
	Point2D pos{dest.X,dest.Y};
	auto convert=palette ? palette : FileSystem::CAMEO_PAL;
	if (!convert) return false;
	surface->DrawSHP(convert,shp,0,&pos,&bounds,BlitterFlags::bf_400,0,0,ZGradient::Ground,1000,0,nullptr,0,0,0);
	return true;
}

DEFINE_HOOK(0x6B9D9C, RGB_PCX_Loader, 0x7)
{
	GET(BSurface*, pSurf, EDI);

	return pSurf->BytesPerPixel == 2 ? 0x6B9EE7 : 0;
}

DEFINE_HOOK(0x5535D0, LoadProgressMgr_Draw_PCXLoadingScreen, 0x6)
{
	LEA_STACK(char*, name, 0x84);

	char pFilename[0x20];
	strcpy_s(pFilename, name);
	_strlwr_s(pFilename);

	const int ScreenWidth = *(int*)0x8A00A4;
	BSurface* pcx = nullptr;

	sprintf_s(Phobos::readBuffer, GameStrings::LSSOBS_SHP /* "ls%sobs.shp" */,
		ScreenWidth != 640 ? GameStrings::_800 /* "800" */ : GameStrings::_640 /* "640" */);
	if (!_stricmp(pFilename, Phobos::readBuffer))
	{
		sprintf_s(Phobos::readBuffer, "ls%sobs.pcx",
			ScreenWidth != 640 ? GameStrings::_800 : GameStrings::_640);
		PCX::Instance.LoadFile(Phobos::readBuffer);
		pcx = PCX::Instance.GetSurface(Phobos::readBuffer);
	}

	if (strstr(pFilename, ".pcx") || pcx)
	{
		if (!pcx)
		{
			PCX::Instance.LoadFile(pFilename);
			pcx = PCX::Instance.GetSurface(pFilename);
		}

		if (pcx)
		{
			GET_BASE(DSurface*, pSurf, 0x60);
			RectangleStruct pSurfBounds = { 0, 0, pSurf->Width, pSurf->Height };
			RectangleStruct pcxBounds = { 0, 0, pcx->Width, pcx->Height };
			RectangleStruct destClip = { (pSurf->Width - pcx->Width) / 2, (pSurf->Height - pcx->Height) / 2, pcx->Width, pcx->Height };

			pSurf->CopyFrom(&pSurfBounds, &destClip, pcx, &pcxBounds, &pcxBounds, true, true);
		}

		return 0x553603;
	}

	return 0;
}

DEFINE_HOOK(0x552FCB, LoadProgressMgr_Draw_PCXLoadingScreen_Campaign, 0x6)
{
	char filename[0x40];
	strcpy_s(filename, ScenarioClass::Instance->LS800BkgdName);
	_strlwr_s(filename);

	if (strstr(filename, ".pcx"))
	{
		PCX::Instance.LoadFile(filename);

		if (auto const pPCX = PCX::Instance.GetSurface(filename))
		{
			GET_BASE(DSurface*, pSurface, 0x60);

			RectangleStruct pSurfBounds = { 0, 0, pSurface->Width, pSurface->Height };
			RectangleStruct pcxBounds = { 0, 0, pPCX->Width, pPCX->Height };
			RectangleStruct destClip = { (pSurface->Width - pPCX->Width) / 2, (pSurface->Height - pPCX->Height) / 2, pPCX->Width, pPCX->Height };

			pSurface->CopyFrom(&pSurfBounds, &destClip, pPCX, &pcxBounds, &pcxBounds, true, true);
		}

		return 0x552FFF;
	}

	return 0;
}

DEFINE_HOOK(0x6A99F3, StripClass_Draw_DrawMissing, 0x6)
{
	GET_STACK(TechnoTypeClass*, pType, 0x34);
	GET(const int, destX, ESI);
	GET(const int, destY, EBP);
	const RectangleStruct rasterBounds { destX, destY, 60, 48 };
	CameoLayers::Begin(pType, destX, destY);
	if (pType)
	{
		if (const auto ext = TechnoTypeExt::TryFetch(pType))
		{
			const int level = ext->ProducesVeteran(HouseClass::CurrentPlayer) ? 2 : 1;
			if (RasterImage::DrawIcon(ext->GetLevelIcon(level), DSurface::Sidebar, rasterBounds))
				return 0x6A9A43;
			if (RasterImage::DrawIcon(ext->Icon.data(), DSurface::Sidebar, rasterBounds))
				return 0x6A9A43;
			const char* name = ext->CameoRaster.data();
			if (HouseClass::CurrentPlayer && ext->CameoIsVeteran(HouseClass::CurrentPlayer))
			{
				if (RasterImage::IsSupported(ext->AltCameoRaster.data()))
					name = ext->AltCameoRaster.data();
				else if (pType->AltCameo || ext->AltCameoPCX.Exists())
					name = nullptr;
			}
			if (RasterImage::Draw(name, DSurface::Sidebar, rasterBounds))
				return 0x6A9A43;
		}
	}

	// The native superweapon branch leaves the TechnoType local null.
	// [ESP+30h] points four bytes before BuildType; +58h/+5Ch are
	// ItemIndex/ItemType relative to that saved pointer (verified in gamemd.exe).
	else
	{
		GET_STACK(const BYTE*, slotBase, 0x30);
		if (slotBase && *reinterpret_cast<const AbstractType*>(slotBase+0x5C)==AbstractType::Special)
		{
			const int index=*reinterpret_cast<const int*>(slotBase+0x58);
			if (const auto sw=SuperWeaponTypeClass::Array.GetItemOrDefault(index))
			{
				if (const auto ext=SWTypeExt::Fetch(sw))
				{
					auto palette=ext->SidebarPal.Convert ? ext->SidebarPal.GetConvert() : FileSystem::CAMEO_PAL;
					if (RasterImage::DrawIcon(ext->Icon.data(),DSurface::Sidebar,rasterBounds,palette))
						return 0x6A9A43;
				}
			}
		}
	}

	GET_STACK(SHPStruct*, pCameo, STACK_OFFSET(0x48C, -0x444));

	if (pCameo)
	{
		const auto pCameoRef = pCameo->AsReference();
		char pFilename[0x20];
		strcpy_s(pFilename, RulesExt::Global()->MissingCameo.data());
		_strlwr_s(pFilename);

		if (!_stricmp(pCameoRef->Filename, GameStrings::XXICON_SHP)
			&& RasterImage::IsSupported(pFilename))
		{
			if (!RasterImage::IsPCX(pFilename))
				return RasterImage::Draw(pFilename, DSurface::Sidebar, rasterBounds) ? 0x6A9A43 : 0;
			PCX::Instance.LoadFile(pFilename);
			if (const auto CameoPCX = PCX::Instance.GetSurface(pFilename))
			{
				GET(const int, destX, ESI);
				GET(const int, destY, EBP);

				RectangleStruct bounds = { destX, destY, 60, 48 };
				PCX::Instance.BlitToSurface(&bounds, DSurface::Sidebar, CameoPCX);

				return 0x6A9A43; //skip drawing shp cameo
			}

		}
	}

	return 0;
}
