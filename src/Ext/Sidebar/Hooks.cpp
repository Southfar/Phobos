#include "Body.h"
#include "SWSidebar/SWSidebarClass.h"

#include <Ext/Side/Body.h>
#include <Ext/Rules/Body.h>
#include <Ext/TechnoType/Body.h>
#include <Drawing.h>
#include <Utilities/BitmapFont.h>
#include <Utilities/ResourcePath.h>
#include <Utilities/RasterImage.h>
#include <Utilities/CameoLayers.h>
#include <array>
#include <CCFileClass.h>
#include <map>
#include <vector>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <algorithm>
#include <set>
#include <string>
#include <Utilities/Debug.h>
#include <Misc/MessageColumn.h>

DEFINE_HOOK(0x6A593E, SidebarClass_InitForHouse_AdditionalFiles, 0x5)
{
	char filename[0x20];

	for (int i = 0; i < 4; i++)
	{
		sprintf_s(filename, "tab%02dpp.shp", i);
		SidebarExt::TabProducingProgress[i] = GameCreate<SHPReference>(filename);
	}

	return 0;
}

DEFINE_HOOK(0x6A5EA1, SidebarClass_UnloadShapes_AdditionalFiles, 0x5)
{
	for (int i = 0; i < 4; i++)
	{
		if (SidebarExt::TabProducingProgress[i])
		{
			GameDelete(SidebarExt::TabProducingProgress[i]);
			SidebarExt::TabProducingProgress[i] = nullptr;
		}
	}

	return 0;
}

DEFINE_HOOK(0x6A6EB1, SidebarClass_DrawIt_ProducingProgress, 0x6)
{
	if (Phobos::UI::ProducingProgress_Show)
	{
		const auto pPlayer = HouseClass::CurrentPlayer;
		const auto pSideExt = SideExt::Fetch(SideClass::Array.GetItem(HouseClass::CurrentPlayer->SideIndex));
		const int XOffset = pSideExt->Sidebar_GDIPositions ? 29 : 32;
		const int XBase = (pSideExt->Sidebar_GDIPositions ? 26 : 20) + pSideExt->Sidebar_ProducingProgress_Offset.Get().X;
		const int YBase = 197 + pSideExt->Sidebar_ProducingProgress_Offset.Get().Y;

		for (int i = 0; i < 4; i++)
		{
			if (const auto pSHP = SidebarExt::TabProducingProgress[i])
			{
				const auto rtti = i == 0 || i == 1 ? AbstractType::BuildingType : AbstractType::InfantryType;
				FactoryClass* pFactory = nullptr;

				if (i != 3)
				{
					pFactory = pPlayer->GetPrimaryFactory(rtti, false, i == 1 ? BuildCat::Combat : BuildCat::DontCare);
				}
				else
				{
					pFactory = pPlayer->GetPrimaryFactory(AbstractType::UnitType, false, BuildCat::DontCare);
					if (!pFactory || !pFactory->Object)
						pFactory = pPlayer->GetPrimaryFactory(AbstractType::UnitType, true, BuildCat::DontCare);
					if (!pFactory || !pFactory->Object)
						pFactory = pPlayer->GetPrimaryFactory(AbstractType::AircraftType, false, BuildCat::DontCare);
				}

				const int idxFrame = pFactory
					? (int)(((double)pFactory->GetProgress() / 54) * (pSHP->Frames - 1))
					: -1;

				Point2D vPos = { XBase + i * XOffset, YBase };
				RectangleStruct sidebarRect = DSurface::Sidebar->GetRect();

				if (idxFrame != -1)
				{
					DSurface::Sidebar->DrawSHP(FileSystem::SIDEBAR_PAL, pSHP, idxFrame, &vPos,
						&sidebarRect, BlitterFlags::bf_400, 0, 0, ZGradient::Ground, 1000, 0, 0, 0, 0, 0);
				}
			}
		}
	}

	return 0;
}

DEFINE_HOOK(0x72FCB5, InitSideRectangles_CenterBackground, 0x5)
{
	if (Phobos::UI::CenterPauseMenuBackground)
	{
		GET(RectangleStruct*, pRect, EAX);
		GET_STACK(const int, width, STACK_OFFSET(0x18, -0x4));
		GET_STACK(const int, height, STACK_OFFSET(0x18, -0x8));

		pRect->X = (width - 168 - pRect->Width) / 2;
		pRect->Y = (height - 32 - pRect->Height) / 2;

		R->EAX(pRect);
	}

	return 0;
}

#pragma region NewButtonsRelated

DEFINE_HOOK(0x692419, DisplayClass_ProcessClickCoords_SkipOnNewButtons, 0x7)
{
	enum { DoNothing = 0x6925FC };

	return (SWSidebarClass::IsEnabled() && SWSidebarClass::Instance.CurrentColumn
		|| SWSidebarClass::Instance.ToggleButton && SWSidebarClass::Instance.ToggleButton->IsHovering
		|| MessageColumnClass::Instance.IsBlocked())
		? DoNothing : 0;
}

DEFINE_HOOK(0x6A5082, SidebarClass_InitClear_InitializeNewButtons, 0x5)
{
	SWSidebarClass::Instance.InitClear();
	MessageColumnClass::Instance.InitClear();
	return 0;
}

DEFINE_HOOK(0x6A5839, SidebarClass_InitIO_InitializeNewButtons, 0x5)
{
	SWSidebarClass::Instance.InitIO();
	MessageColumnClass::Instance.InitIO();
	return 0;
}

DEFINE_HOOK_AGAIN(0x4E13B2, GadgetClass_DTOR_ClearCurrentOverGadget, 0x6)
DEFINE_HOOK(0x4E1A84, GadgetClass_DTOR_ClearCurrentOverGadget, 0x6)
{
	GadgetClass* const pThis = (R->Origin() == 0x4E1A84) ? R->ESI<GadgetClass*>() : R->ECX<GadgetClass*>();
	AnnounceInvalidPointer(Make_Global<GadgetClass*>(0x8B3E94), pThis);
	return 0;
}

#pragma endregion

namespace
{
	const BitmapFont::Font* FindIconFont(const char* name)
	{
		if (!*name || !_stricmp(name, "none"))
			return nullptr;
		if (!_stricmp(name, "default") || !std::strcmp(name, "6") ||
			!std::strcmp(name, "8") || !std::strcmp(name, "9"))
			name = "GAME.FNT";
		const auto normalized = ResourcePath::Normalize(name);
		name = normalized.c_str();
		// Explicit directories denote loose files; never substitute a same-name MIX entry.
		if (ResourcePath::IsQualified(normalized))
		{
			const auto attributes = GetFileAttributesA(name);
			if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY))
				return nullptr;
		}
		static std::map<std::string, BitmapFont::Font> cache;
		static std::set<std::string> failed;
		if (const auto it = cache.find(name); it != cache.end())
			return &it->second;
		if (failed.count(name) || cache.size() >= 16 || failed.size() >= 128)
			return nullptr;

		BitmapFont::Font font;
		bool loaded = false;
		CCFileClass file(name);
		if (file.Exists() && file.Open(FileAccessMode::Read))
		{
			const int length = file.GetFileSize();
			if (length > 0 && length <= 8 * 1024 * 1024)
			{
				std::vector<uint8_t> bytes(length);
				if (file.ReadBytes(bytes.data(), length) == length)
					loaded = BitmapFont::Decode(bytes, font);
			}
			file.Close();
		}
		if (!loaded)
		{
			failed.emplace(name);
			Debug::Log("[CameoText font] Missing, invalid or unsupported font: %s\n", name);
			return nullptr;
		}
		Debug::Log("[CameoText font] Loaded %s glyphs=%u height=%d legacy=%d\n",
			name, static_cast<unsigned int>(font.Glyphs.size()), font.Height,
			font.EmbeddedOutline ? 1 : 0);
		return &cache.emplace(name, std::move(font)).first->second;
	}

	// A shared 16-bit surface compositor: TS uses its embedded outline
	// indices, YR glyphs receive a separate black outline pass.
	void DrawCameoInscription(DSurface* surface, const BitmapFont::Font& font,
		const wchar_t* text, int x, int y, Point2D offset)
	{
		if (!surface || surface->GetBytesPerPixel() != 2)
			return;
		const RectangleStruct clip = Drawing::Intersect(
			RectangleStruct { x, y, 60, 48 }, surface->GetRect());
		if (clip.Width <= 0 || clip.Height <= 0)
			return;
		const auto lines = BitmapFont::Wrap(font, text, 58);
		if (lines.empty())
			return;
		const int pitch = surface->GetPitch() / sizeof(WORD);
		auto target = static_cast<WORD*>(surface->Lock(clip.X, clip.Y));
		if (!target)
			return;
		const auto white = static_cast<WORD>(Drawing::RGB_To_Int(255, 255, 255));
		const auto black = static_cast<WORD>(Drawing::RGB_To_Int(0, 0, 0));
		const auto put = [&](int px, int py, WORD color)
		{
			const int dx = px - clip.X, dy = py - clip.Y;
			if (dx >= 0 && dy >= 0 && dx < clip.Width && dy < clip.Height)
				target[dy * pitch + dx] = color;
		};

		const int bottom = (std::min)(offset.Y, 48 - font.Height);
		const int passes = font.EmbeddedOutline ? 1 : 2;
		for (int pass = 0; pass < passes; ++pass)
		{
			int yy = bottom;
			for (auto line = lines.rbegin(); line != lines.rend(); ++line, yy -= font.LineHeight)
			{
				if (yy + font.Height <= 0)
					break;
				int xx = x + 30 + offset.X - BitmapFont::Measure(font, *line) / 2;
				for (const wchar_t c : *line)
				{
					const auto glyph = font.Find(static_cast<uint32_t>(c));
					if (glyph)
					{
						for (int gy = 0; gy < glyph->Height; ++gy)
							for (int gx = 0; gx < glyph->Width; ++gx)
							{
								const auto pixel = glyph->Pixels[gy * glyph->Width + gx];
								if (!pixel)
									continue;
								const int px = xx + gx, py = y + yy + glyph->Y + gy;
								if (font.EmbeddedOutline)
									put(px, py, pixel == 2 || pixel == 3 ? black : white);
								else if (pass == 0)
								{
									for (int sy = -1; sy <= 1; ++sy)
										for (int sx = -1; sx <= 1; ++sx)
											put(px + sx, py + sy, black);
								}
								else
									put(px, py, white);
							}
					}
					xx += font.Advance(static_cast<uint32_t>(c));
				}
			}
		}
		surface->Unlock();
	}
}

namespace
{
	struct CameoPass
	{
		TechnoTypeClass* Type = nullptr;
		int X = 0, Y = 0;
		RectangleStruct Clip {};
		CameoLayers::Stack Layers;
		std::array<WORD, 60 * 48> Background {};
		bool Captured = false;
	};
	CameoPass pass;

	WORD Blend(WORD target, int r, int g, int b, int alpha)
	{
		if (alpha <= 0) return target;
		if (alpha < 255)
		{
			BYTE tr, tg, tb;
			Drawing::Int_To_RGB(target, tr, tg, tb);
			r=(r*alpha+tr*(255-alpha)+127)/255;
			g=(g*alpha+tg*(255-alpha)+127)/255;
			b=(b*alpha+tb*(255-alpha)+127)/255;
		}
		return static_cast<WORD>(Drawing::RGB_To_Int(r,g,b));
	}

	bool Matches(TechnoTypeClass* type, int x, int y)
	{
		return pass.Captured && pass.Type==type && pass.X==x && pass.Y==y;
	}

	void DrawCameoOverlays()
	{
		auto surface=DSurface::Sidebar;
		if (!surface || !pass.Captured) return;
		for (const auto& kv : pass.Layers)
		{
			if (kv.first < 0) continue;
			const auto& layer=kv.second;
			const auto image=layer.Image.empty() ? RasterImage::View{} : RasterImage::Pixels(layer.Image.c_str());
			if (!layer.Image.empty() && !image.RGBA) continue;
			if (!image.RGBA && layer.Red < 0) continue;
			const int width=image.RGBA ? image.Width : 60;
			const int height=image.RGBA ? image.Height : 48;
			const auto clip=Drawing::Intersect(pass.Clip, RectangleStruct{pass.X+layer.X,pass.Y+layer.Y,width,height});
			if (clip.Width<=0 || clip.Height<=0) continue;
			const int pitch=surface->GetPitch()/sizeof(WORD);
			auto target=static_cast<WORD*>(surface->Lock(clip.X,clip.Y));
			if (!target) continue;
			for (int y=0;y<clip.Height;++y)
				for (int x=0;x<clip.Width;++x)
				{
					const int lx=clip.X+x-pass.X-layer.X, ly=clip.Y+y-pass.Y-layer.Y;
					int a=layer.Alpha(lx,ly,false);
					if (!a) continue;
					int r=layer.Red,g=layer.Green,b=layer.Blue;
					if (image.RGBA)
					{
						const auto src=image.RGBA+(static_cast<size_t>(ly)*width+lx)*4;
						const int sa=src[3];
						if (layer.Red>=0)
						{
							r=(src[0]*sa+r*(255-sa)+127)/255;
							g=(src[1]*sa+g*(255-sa)+127)/255;
							b=(src[2]*sa+b*(255-sa)+127)/255;
						}
						else
						{
							r=src[0];g=src[1];b=src[2];
							a=(a*sa+127)/255;
						}
					}
					auto& dst=target[y*pitch+x];
					dst=Blend(dst,r,g,b,a);
				}
			surface->Unlock();
		}
	}

	void FinishCameo()
	{
		auto surface=DSurface::Sidebar;
		if (!surface || !pass.Captured) return;
		const auto base=pass.Layers.find(-1);
		if (base!=pass.Layers.end())
		{
			const auto& layer=base->second;
			const int pitch=surface->GetPitch()/sizeof(WORD);
			if (auto target=static_cast<WORD*>(surface->Lock(pass.Clip.X,pass.Clip.Y)))
			{
				for (int y=0;y<pass.Clip.Height;++y)
					for (int x=0;x<pass.Clip.Width;++x)
					{
						const int a=layer.Alpha(pass.Clip.X+x-pass.X,pass.Clip.Y+y-pass.Y,true);
						if (a==255) continue;
						const auto bg=pass.Background[y*60+x];
						auto& dst=target[y*pitch+x];
						if (!a) dst=bg;
						else
						{
							BYTE r,g,b;
							Drawing::Int_To_RGB(dst,r,g,b);
							dst=Blend(bg,r,g,b,a);
						}
					}
				surface->Unlock();
			}
		}
		pass.Captured=false;
		pass.Layers.clear();
	}
}

void CameoLayers::Begin(TechnoTypeClass* type, int x, int y)
{
	pass.Captured=false;
	pass.Layers.clear();
	const auto surface=DSurface::Sidebar;
	if (!type || !surface || surface->GetBytesPerPixel()!=2) return;
	const auto ext=TechnoTypeExt::TryFetch(type);
	if (!ext) return;
	const auto& global=RulesExt::Global()->CameoComposition;
	const auto& local=ext->CameoComposition;
	if (global.Entries.empty() && local.Entries.empty()) return;
	const int level=ext->ProducesVeteran(HouseClass::CurrentPlayer) ? 2 : 1;
	pass.Layers=Resolve(global,local,level);
	if (pass.Layers.empty()) return;
	pass.Clip=Drawing::Intersect(RectangleStruct{x,y,60,48},surface->GetRect());
	if (pass.Clip.Width<=0 || pass.Clip.Height<=0) return;
	const int pitch=surface->GetPitch()/sizeof(WORD);
	auto target=static_cast<WORD*>(surface->Lock(pass.Clip.X,pass.Clip.Y));
	if (!target) return;
	pass.Type=type;pass.X=x;pass.Y=y;
	const auto base=pass.Layers.find(-1);
	const bool fill=base!=pass.Layers.end() && base->second.Red>=0;
	const WORD color=fill ? static_cast<WORD>(Drawing::RGB_To_Int(base->second.Red,base->second.Green,base->second.Blue)) : 0;
	for (int yy=0;yy<pass.Clip.Height;++yy)
		for (int xx=0;xx<pass.Clip.Width;++xx)
		{
			auto& dst=target[yy*pitch+xx];
			pass.Background[yy*60+xx]=dst;
			if (fill) dst=color;
		}
	surface->Unlock();
	pass.Captured=true;
}

// Experimental dynamic inscriptions for the normal production strip.
// The vanilla routine initializes [ESP+34h] to null per slot, then stores
// the resolved TechnoType there. ESI/EBP are the cameo's top-left coordinates.
// This site follows the base cameo/disabled tint and precedes later overlays.
DEFINE_HOOK(0x6A9AFB, StripClass_Draw_DynamicCameoText, 0x6)
{
	GET_STACK(TechnoTypeClass*, pType, 0x34);
	GET(const int, x, ESI);
	GET(const int, y, EBP);

	const bool composed = Matches(pType, x, y);
	if (composed)
		DrawCameoOverlays();

	if (pType && pType->UIName && pType->UIName[0])
	{
		const auto rules = RulesExt::Global();
		if (const auto pExt = TechnoTypeExt::TryFetch(pType))
		{
			const char* localFont = pExt->IconFont.data();
			const char* globalFont = rules->IconFont.data();
			const char* fontName = *localFont ? localFont : (*globalFont ? globalFont : "none");
			if (const auto font = FindIconFont(fontName))
			{
				const auto offset = pExt->IconTextOffset.Get(rules->IconTextOffset.Get());
				DrawCameoInscription(DSurface::Sidebar, *font, pType->UIName, x, y, offset);
			}
		}
	}

	if (composed)
		FinishCameo();

	// Replay overwritten TEST BL,BL / JZ / XOR ECX,ECX explicitly.
	// Both destinations overwrite flags before using them.
	if (!(R->EBX<DWORD>() & 0xFF))
		return 0x6A9B4B;

	R->ECX(0);
	return 0x6A9B01;
}
