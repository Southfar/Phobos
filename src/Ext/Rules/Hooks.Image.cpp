#include "Body.h"
#include <Ext/TechnoType/Body.h>
#include <Utilities/ResourcePath.h>
#include <Utilities/Patch.h>
#include <wincrypt.h>
#include <array>
#include <cstring>
#include <vector>

#pragma comment(lib, "crypt32.lib")

namespace
{
	using ResourcePath::Format;
	using ResourcePath::Nomination;

	// The matching YR 1.001 decompilation identifies the main body's two
	// CCFileClass constructions at the beginning of Fetch_Voxel_Image.
	// Do not guess individual instruction addresses or overwrite a modified
	// loader: require the exact matched function bytes and ten direct calls.
	// https://github.com/gibbo101/ra2-decomp/blob/master/src/objtype.cpp
	constexpr DWORD VoxelLoader = 0x5F8110;
	constexpr DWORD VoxelLoaderSize = 3019;
	constexpr DWORD FileCtor = 0x4739F0;
	constexpr char VoxelLoaderSHA256[] =
		"fff00c924e6d45191e503597964ad95f0481ea6efba2e2dbbf190837baad62cc";

	// Only explicit, synchronous calls to LoadVoxel enter this scope.
	// All ordinary game calls pass through the original constructor.
	const Nomination* ActiveNomination = nullptr;
	struct ScopedNomination
	{
		const Nomination* Previous;
		explicit ScopedNomination(const Nomination& value)
			: Previous(ActiveNomination) { ActiveNomination = &value; }
		~ScopedNomination() { ActiveNomination = Previous; }
	};

	using FileConstructor = CCFileClass* (__thiscall*)(CCFileClass*, const char*);

	CCFileClass* __fastcall MainVoxelFile(CCFileClass* self, void*, const char* filename)
	{
		return reinterpret_cast<FileConstructor>(FileCtor)(self,
			ActiveNomination ? ActiveNomination->Image.c_str() : filename);
	}

	CCFileClass* __fastcall MainHVAFile(CCFileClass* self, void*, const char* filename)
	{
		return reinterpret_cast<FileConstructor>(FileCtor)(self,
			ActiveNomination ? ActiveNomination->HVA.c_str() : filename);
	}

	bool LoaderMatches()
	{
		MEMORY_BASIC_INFORMATION mbi {};
		const auto bytes = reinterpret_cast<const BYTE*>(VoxelLoader);
		if (!VirtualQuery(bytes, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT ||
			(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) ||
			reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize <
				VoxelLoader + VoxelLoaderSize)
			return false;
		std::array<BYTE, 32> hash {};
		DWORD size = static_cast<DWORD>(hash.size());
		if (!CryptHashCertificate(0, CALG_SHA_256, 0, bytes, VoxelLoaderSize,
			hash.data(), &size) || size != hash.size())
			return false;
		constexpr char hex[] = "0123456789abcdef";
		char actual[65] {};
		for (size_t i = 0; i < hash.size(); ++i)
		{
			actual[i * 2] = hex[hash[i] >> 4];
			actual[i * 2 + 1] = hex[hash[i] & 15];
		}
		return std::strcmp(actual, VoxelLoaderSHA256) == 0;
	}

	DWORD CallTarget(DWORD address)
	{
		const auto p = reinterpret_cast<const BYTE*>(address);
		if (*p != 0xE8) return 0;
		DWORD relative = 0;
		std::memcpy(&relative, p + 1, sizeof(relative));
		return address + 5 + relative; // 32-bit relative CALL, modulo 2^32
	}

	bool InstallVoxelRedirect()
	{
		static bool attempted = false;
		static bool installed = false;
		if (attempted) return installed;
		attempted = true;
		if (!LoaderMatches())
		{
			Debug::Log("[ResourcePath] Native voxel loader does not match YR 1.001; explicit VXL paths disabled.\n");
			return false;
		}
		std::vector<DWORD> calls;
		for (DWORD i = VoxelLoader; i + 5 <= VoxelLoader + VoxelLoaderSize; ++i)
			if (CallTarget(i) == FileCtor) calls.push_back(i);
		if (calls.size() != 10)
		{
			Debug::Log("[ResourcePath] Unexpected native voxel file constructor call count: %u; explicit VXL paths disabled.\n",
				static_cast<unsigned>(calls.size()));
			return false;
		}
		const auto vxl = reinterpret_cast<DWORD>(&MainVoxelFile);
		const auto hva = reinterpret_cast<DWORD>(&MainHVAFile);
		Patch::Apply_CALL(calls[0], vxl);
		Patch::Apply_CALL(calls[1], hva);
		if (CallTarget(calls[0]) != vxl || CallTarget(calls[1]) != hva)
		{
			Patch::Apply_CALL(calls[0], FileCtor);
			Patch::Apply_CALL(calls[1], FileCtor);
			Debug::Log("[ResourcePath] Voxel redirection installation failed.\n");
			return false;
		}
		installed = true;
		Debug::Log("[ResourcePath] Native main VXL/HVA redirection installed at %08X and %08X.\n",
			calls[0], calls[1]);
		return true;
	}

	// Qualified paths must exist as loose files. An absent qualified file is
	// not allowed to fall back to a same-named MIX entry. Bare names use CCFile.
	bool Exists(const std::string& path)
	{
		if (path.empty() || path.size() >= MAX_PATH) return false;
		if (ResourcePath::IsQualified(path))
		{
			const auto attributes = GetFileAttributesA(path.c_str());
			if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY))
				return false;
		}
		CCFileClass file(path.c_str());
		return file.Exists();
	}

	// Basic structural preflight before the original loaders allocate buffers.
	// This is not a complete VXL/SHP decoder or validation of every span/frame.
	template<typename Header>
	bool ReadHeader(const std::string& path, Header& header, int& size)
	{
		if (!Exists(path)) return false;
		CCFileClass file(path.c_str());
		if (!file.Open(FileAccessMode::Read)) return false;
		size = file.GetFileSize();
		const bool ok = size >= static_cast<int>(sizeof(Header)) && file.Read(header);
		file.Close();
		return ok;
	}

	struct VXLHeader
	{
		char Name[16];
		int Palettes;
		int Sections;
		int Tailers;
		int DataBytes;
	};
	struct HVAHeader
	{
		char Name[16];
		int Frames;
		int Sections;
	};
	struct SHPHeader
	{
		unsigned short Type, Width, Height, Frames;
	};
	static_assert(sizeof(VXLHeader) == 32 && sizeof(HVAHeader) == 24 && sizeof(SHPHeader) == 8);

	bool Validate(const Nomination& n)
	{
		int size = 0;
		if (n.ImageFormat == Format::SHP)
		{
			SHPHeader h {};
			return ReadHeader(n.Image, h, size) && h.Type == 0 && h.Width > 0 &&
				h.Height > 0 && h.Frames > 0 && h.Width <= 32767 && h.Height <= 32767 &&
				h.Frames <= 32767 && 8LL + 24LL * h.Frames <= size;
		}
		VXLHeader v {};
		HVAHeader h {};
		int hvaSize = 0;
		if (!ReadHeader(n.Image, v, size) || !ReadHeader(n.HVA, h, hvaSize))
			return false;
		if (std::memcmp(v.Name, "Voxel Animation", 15) || v.Palettes <= 0 ||
			v.Sections <= 0 || v.Tailers < v.Sections || v.DataBytes <= 0 ||
			h.Sections != v.Sections || h.Frames <= 0)
			return false;
		const long long vxlBytes = 32LL + 770LL * v.Palettes + 28LL * v.Sections +
			v.DataBytes + 92LL * v.Tailers;
		const long long matrixCount = 1LL * h.Frames * h.Sections;
		return vxlBytes <= size && matrixCount <= 0x7FFFFFFF / 48 &&
			24LL + 16LL * h.Sections + 48LL * matrixCount <= hvaSize;
	}

	bool Supports(TechnoTypeClass* type, Format f)
	{
		if (type->WhatAmI() == AbstractType::InfantryType) return f == Format::SHP;
		return type->WhatAmI() == AbstractType::UnitType ||
			type->WhatAmI() == AbstractType::AircraftType;
	}

	bool LoadExplicit(TechnoTypeClass* type)
	{
		const auto ext = TechnoTypeExt::TryFetch(type);
		if (!ext || ext->ExplicitImageResource.empty()) return false;
		Nomination n;
		if (!ResourcePath::Resolve(ext->ExplicitImageResource, ext->ExplicitHVAResource, n) ||
			!Supports(type, n.ImageFormat) || !Validate(n))
		{
			Debug::Log("[ResourcePath][%s] Resource absent, invalid or incompatible; retaining native image.\n", type->ID);
			type->Voxel = ext->ResourceLegacyVoxel;
			return false;
		}

		if (n.ImageFormat == Format::VXL)
		{
			if (!InstallVoxelRedirect())
			{
				type->Voxel = ext->ResourceLegacyVoxel;
				return false;
			}
			{
				ScopedNomination scope(n);
				type->LoadVoxel();
			}
			if (!type->MainVoxel.VXL || !type->MainVoxel.HVA)
			{
				Debug::Log("[ResourcePath][%s] Explicit voxel failed to load; retrying native nomination.\n", type->ID);
				type->Voxel = ext->ResourceLegacyVoxel;
				if (type->Voxel) type->LoadVoxel();
				return false;
			}
			type->Voxel = true;
			// Fetch_Voxel_Image performs HVA scaling, auxiliary loads, dimension
			// calculation and cache invalidation. The native TechnoType reader
			// normally sets these centers immediately after that call. Repeat
			// that small calculation for this later explicit replacement.
			const auto tail = type->MainVoxel.VXL->leaSectionTailer(0, 0);
			if (tail)
			{
				type->VoxelScaleX = static_cast<unsigned char>(tail->size_X) * 0.5;
				type->VoxelScaleY = static_cast<unsigned char>(tail->size_Y) * 0.5 + 0.5;
			}
		}
		else
		{
			const auto image = static_cast<SHPStruct*>(FileSystem::LoadFile(n.Image.c_str(), false));
			Debug::Log("[ResourcePath][%s] SHP nomination %s -> %p (previous %p)\n",
				type->ID,n.Image.c_str(),static_cast<void*>(image),static_cast<void*>(type->Image));
			if (!image)
			{
				Debug::Log("[ResourcePath][%s] Explicit SHP failed to load; retaining native image.\n", type->ID);
				type->Voxel = ext->ResourceLegacyVoxel;
				if (type->Voxel) type->LoadVoxel();
				return false;
			}
			if (type->ImageAllocated && type->Image && type->Image != image)
				YRMemory::Deallocate(type->Image);
			type->Image = image;
			type->ImageAllocated = false;
			type->Voxel = false;
			type->MaxDimension = (std::max)(8, (std::max)(static_cast<int>(image->Width), static_cast<int>(image->Height)));
		}
		Debug::Log("[ResourcePath][%s] Loaded %s%s%s.\n", type->ID, n.Image.c_str(),
			n.HVA.empty() ? "" : " with ", n.HVA.c_str());
		return true;
	}
}

// Runs at the existing TechnoType ReadINI Speed hook, before the native
// TechnoType routine chooses voxel versus SHP handling. The concrete-type
// image-swap hooks below perform the explicit load; no art section is renamed.
void PrepareExplicitImage(TechnoTypeClass* type, CCINIClass* ini)
{
	const auto ext = TechnoTypeExt::TryFetch(type);
	if (!ext || !ini) return;
	char image[512] {};
	char hva[512] {};
	ini->ReadString(type->ID, "Image/Resource", ext->ExplicitImageResource.c_str(), image, sizeof(image));
	ini->ReadString(type->ID, "HVA/Resource", ext->ExplicitHVAResource.c_str(), hva, sizeof(hva));
	if (!*image) return;

	ext->ResourceLegacyVoxel = type->Voxel;
	ext->ExplicitImageResource.clear();
	ext->ExplicitHVAResource.clear();
	Nomination n;
	if (!ResourcePath::Resolve(image, hva, n) || !Supports(type, n.ImageFormat) ||
		!Validate(n) || (n.ImageFormat == Format::VXL && !InstallVoxelRedirect()))
	{
		Debug::Log("[ResourcePath][%s] Rejected explicit image/HVA; native nomination retained.\n", type->ID);
		return;
	}
	ext->ExplicitImageResource = n.Image;
	ext->ExplicitHVAResource = n.ImageFormat == Format::VXL ? ResourcePath::Normalize(hva) : std::string {};
	type->Voxel = n.ImageFormat == Format::VXL;
}


static void ReplaceImageInfantry(InfantryTypeClass* pType)
{
	if (LoadExplicit(pType)) return;
	if (!Phobos::Config::ArtImageSwap) return;
	char nameBuffer[0x19];
	if (CCINIClass::INI_Art.ReadString(pType->ImageFile, "Image", 0, nameBuffer, 0x19) != 0)
	{
		Debug::Log("Replacing image for %s with %s.\n", pType->ImageFile, nameBuffer);
		char filename[260];
		_makepath_s(filename, 0, 0, nameBuffer, ".SHP");
		pType->Image = GameCreate<SHPReference>(filename);
	}
}

static void ReplaceImageUnit(UnitTypeClass* pType)
{
	if (LoadExplicit(pType)) return;
	if (!Phobos::Config::ArtImageSwap) return;
	char nameBuffer[0x19];
	if (CCINIClass::INI_Art.ReadString(pType->ImageFile, "Image", 0, nameBuffer, 0x19) != 0)
	{
		Debug::Log("Replacing image for %s with %s.\n", pType->ImageFile, nameBuffer);
		if (pType->Voxel)
		{
			char savedName[0x19];
			strcpy_s(savedName, pType->ImageFile);
			strcpy_s(pType->ImageFile, nameBuffer);
			pType->LoadVoxel();
			strcpy_s(pType->ImageFile, savedName);
		}
		else
		{
			char filename[260];
			_makepath_s(filename, 0, 0, nameBuffer, ".SHP");
			pType->Image = GameCreate<SHPReference>(filename);
		}
	}
}

static void ReplaceImageAircraft(AircraftTypeClass* pType)
{
	if (LoadExplicit(pType)) return;
	if (!Phobos::Config::ArtImageSwap) return;
	char nameBuffer[0x19];
	if (CCINIClass::INI_Art.ReadString(pType->ImageFile, "Image", 0, nameBuffer, 0x19) != 0)
	{
		if (pType->Voxel)
		{
			Debug::Log("Replacing image for %s with %s.\n", pType->ImageFile, nameBuffer);
			char savedName[0x19];
			strcpy_s(savedName, pType->ImageFile);
			strcpy_s(pType->ImageFile, nameBuffer);
			pType->LoadVoxel();
			strcpy_s(pType->ImageFile, savedName);
		}
	}
}

DEFINE_HOOK(0x524734, InfantryTypeClass_ReadINI, 0x6)
{
	GET(InfantryTypeClass*, pType, ESI);
	ReplaceImageInfantry(pType);

	return 0;
}

DEFINE_HOOK(0x524B53, InfantryTypeClass_Load, 0x5)
{
	// The existing art-swap path corrected EDI at this location. Avoid
	// changing EDI when ArtImageSwap is disabled; use a local pointer then.
	if (Phobos::Config::ArtImageSwap)
	{
		R->EDI(R->EDI() - 0xE20);
		GET(TechnoTypeClass*, pType, EDI);
		ReplaceImageInfantry(abstract_cast<InfantryTypeClass*>(pType));
	}
	else
	{
		auto const pType = reinterpret_cast<InfantryTypeClass*>(R->EDI() - 0xE20);
		LoadExplicit(pType);
	}

	return 0;
}

DEFINE_HOOK(0x747B49, UnitTypeClass_ReadINI, 0x6)
{
	GET(UnitTypeClass*, pType, EDI);
	ReplaceImageUnit(pType);

	return 0;
}

DEFINE_HOOK(0x74809E, UnitTypeClass_Load, 0x9)
{
	GET(TechnoTypeClass*, pType, ESI);
	ReplaceImageUnit(abstract_cast<UnitTypeClass*>(pType));

	return 0;
}

DEFINE_HOOK(0x41CD54, AircraftTypeClass_ReadINI, 0x6)
{
	GET(AircraftTypeClass*, pType, ESI);
	ReplaceImageAircraft(pType);

	return 0;
}

DEFINE_HOOK(0x41CE7E, AircraftTypeClass_Load, 0x6)
{
	GET(TechnoTypeClass*, pType, ESI);
	ReplaceImageAircraft(abstract_cast<AircraftTypeClass*>(pType));

	return 0;
}
