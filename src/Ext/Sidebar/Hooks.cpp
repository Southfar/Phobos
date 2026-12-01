#include "Body.h"
#include "SWSidebar/SWSidebarClass.h"

#include <Ext/Side/Body.h>
#include <Ext/Rules/Body.h>
#include <Ext/TechnoType/Body.h>
#include <Drawing.h>
#include <BitFont.h>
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
#include <tuple>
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
	// Validate the native Unicode FNT layouts before calling the game loader.
	// Offsets derived from gamemd.exe 0x433990..0x433BFF.
	bool ValidateCameoFont(const char* name)
	{
		CCFileClass file(name);
		if (!file.Exists() || !file.Open(FileAccessMode::Read))
			return false;
		const int length = file.GetFileSize();
		if (length < 36 || length > 8 * 1024 * 1024)
		{
			file.Close();
			return false;
		}
		std::vector<BYTE> bytes(length);
		const int read = file.ReadBytes(bytes.data(), length);
		file.Close();
		if (read != length)
			return false;
		const auto u32 = [&](size_t offset)
		{
			uint32_t value;
			std::memcpy(&value, bytes.data() + offset, sizeof(value));
			return value;
		};
		const auto u16 = [&](size_t offset)
		{
			uint16_t value;
			std::memcpy(&value, bytes.data() + offset, sizeof(value));
			return value;
		};

		const bool full = std::memcmp(bytes.data(), "fonT", 4) == 0;
		const bool ranged = std::memcmp(bytes.data(), "FoNt", 4) == 0;
		if (!full && !ranged)
			return false;
		const auto width = u32(4);
		const auto stride = u32(8);
		const auto height = u32(12);
		const auto lines = u32(16);
		const auto entries = u32(20);
		const auto recordSize = u32(24);
		if (!width || width > 255 || !stride || stride > 64 ||
			!height || height > 64 || !lines || lines > 128 ||
			!entries || entries > 65535 || recordSize < 1 + stride * height ||
			recordSize > 8192)
			return false;

		std::vector<uint16_t> mapping(65536, 0);
		size_t bitmapOffset = 0;
		size_t count = 0;
		if (full)
		{
			bitmapOffset = 28 + 65536 * 2;
			if (bytes.size() < bitmapOffset)
				return false;
			count = entries;
			for (size_t i = 0; i < mapping.size(); ++i)
				mapping[i] = u16(28 + i * 2);
		}
		else
		{
			const size_t table = u32(28);
			bitmapOffset = u32(32);
			if (table < 36 || table > bytes.size() ||
				entries > (bytes.size() - table) / 12 ||
				bitmapOffset < 36 || bitmapOffset > bytes.size())
				return false;
			for (size_t i = 0; i < entries; ++i)
			{
				const size_t pos = table + i * 12;
				const uint32_t firstIndex = u16(pos);
				const auto first = u32(pos + 4);
				const auto last = u32(pos + 8);
				if (first > last || last > 65535 ||
					firstIndex + last - first >= 65535)
					return false;
				for (uint32_t cp = first; cp <= last; ++cp)
				{
					if (mapping[cp])
						return false;
					mapping[cp] = static_cast<uint16_t>(1 + firstIndex + cp - first);
					++count;
				}
			}
		}
		if (!count || count > 65535 || bitmapOffset > bytes.size() ||
			count > (bytes.size() - bitmapOffset) / recordSize)
			return false;
		// The native constructor derives its missing-character glyph from X.
		if (!mapping[L'X'])
			return false;
		size_t mapped = 0;
		for (const auto index : mapping)
		{
			if (index > count)
				return false;
			if (index)
				++mapped;
		}
		if (mapped != count)
			return false;
		for (size_t i = 0; i < count; ++i)
			if (bytes[bitmapOffset + i * recordSize] > stride * 8)
				return false;
		return true;
	}

	struct CachedCameoFont
	{
		// The native constructor/destructor operate on the YR 0x44-byte layout.
		// Keep successful instances for the process lifetime; no engine object
		// is destroyed by the C++ cache during DLL shutdown.
		alignas(BitFont) unsigned char Storage[sizeof(BitFont)] {};
		BitFont* Font = nullptr;
	};
	static_assert(sizeof(BitFont) == 0x44, "Unexpected YR BitFont layout");

	BitFont* FindCameoFont(const char* name)
	{
		if (!_stricmp(name, "GAME.FNT") || !_stricmp(name, "default") ||
			!std::strcmp(name, "6") || !std::strcmp(name, "8") ||
			!std::strcmp(name, "9"))
			return BitFont::Instance;
		if (!*name || !_stricmp(name, "none"))
			return nullptr;
		static std::map<std::string, CachedCameoFont> cache;
		const auto existing = cache.find(name);
		if (existing != cache.end())
			return existing->second.Font;
		if (cache.size() >= 16)
			return nullptr;
		auto& slot = cache.try_emplace(name).first->second;
		const size_t len = std::strlen(name);
		if (len < 5 || _stricmp(name + len - 4, ".fnt") ||
			!ValidateCameoFont(name))
		{
			Debug::Log("[CameoText font] Missing, invalid or unsupported font: %s\n", name);
			return nullptr;
		}
		using Constructor = BitFont* (__thiscall*)(BitFont*, const char*);
		const auto construct = reinterpret_cast<Constructor>(0x433880);
		auto font = construct(reinterpret_cast<BitFont*>(slot.Storage), name);
		if (!font || !font->InternalPTR || !font->Pointer_8)
		{
			if (font)
			{
				using Destructor = void (__thiscall*)(BitFont*);
				reinterpret_cast<Destructor>(0x433940)(font);
			}
			Debug::Log("[CameoText font] Native load failed: %s\n", name);
			return nullptr;
		}
		slot.Font = font;
		Debug::Log("[CameoText font] Loaded %s object=%p height=%d\n",
			name, static_cast<void*>(font), font->InternalPTR->FontHeight);
		return font;
	}

	struct ScopedCameoFont
	{
		BitFont*& Active;
		BitFont* Previous;
		explicit ScopedCameoFont(BitFont* font)
			: Active(*reinterpret_cast<BitFont**>(0x89C4D0)), Previous(Active)
		{
			Active = font;
		}
		~ScopedCameoFont() { Active = Previous; }
		ScopedCameoFont(const ScopedCameoFont&) = delete;
		ScopedCameoFont& operator=(const ScopedCameoFont&) = delete;
	};

	// Measure in the selected font; break at spaces/hyphens when possible,
	// otherwise break between BMP characters. Draw the last line at Offset.Y.
	std::vector<std::wstring> CameoLines(BitFont* font, const wchar_t* text)
	{
		constexpr int maxWidth = 58;
		std::vector<std::wstring> lines;
		std::wstring remaining(text);
		while (!remaining.empty() && lines.size() < 64)
		{
			const auto first = remaining.find_first_not_of(L" \t\r\n");
			if (first == std::wstring::npos)
				break;
			remaining.erase(0, first);
			const size_t limit = remaining.find_first_of(L"\r\n");
			const size_t end = limit == std::wstring::npos ? remaining.size() : limit;
			size_t fit = 0, wordBreak = 0;
			for (size_t i = 1; i <= end; ++i)
			{
				const auto candidate = remaining.substr(0, i);
				int width = 0, height = 0;
				if (!font->GetTextDimension(candidate.c_str(), &width, &height, 0) || width > maxWidth)
					break;
				fit = i;
				if (remaining[i - 1] == L' ' || remaining[i - 1] == L'-')
					wordBreak = i;
			}
			if (!fit)
			{
				// A glyph wider than the cameo is not renderable here.
				remaining.erase(0, 1);
				continue;
			}
			const size_t take = fit < end && wordBreak ? wordBreak : fit;
			auto line = remaining.substr(0, take);
			const auto last = line.find_last_not_of(L" \t");
			if (last != std::wstring::npos)
				lines.push_back(line.substr(0, last + 1));
			remaining.erase(0, take);
		}
		return lines;
	}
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

	if (pType && pType->UIName && pType->UIName[0])
	{
		const auto rules = RulesExt::Global();
		if (const auto pExt = TechnoTypeExt::TryFetch(pType))
		{
			const char* localFont = pExt->CameoText_Font.data();
			const char* fontName = *localFont ? localFont : rules->CameoText_Font.data();
			const bool legacyEnabled = pExt->CameoText.Get(rules->CameoText);
			// A filename alone activates text. An explicit local legacy no
			// suppresses an inherited font, not a locally specified font.
			const bool enabled = *localFont || (*fontName
				? pExt->CameoText.Get(true) : legacyEnabled);
			if (enabled)
			{
				if (!*fontName)
					fontName = "GAME.FNT";
				const auto font = FindCameoFont(fontName);
				if (font && font->InternalPTR && DSurface::Sidebar)
				{
					const auto offset = pExt->CameoText_Offset.Get(rules->CameoText_Offset.Get());
					ScopedCameoFont scope(font);
					auto surface = DSurface::Sidebar;
					RectangleStruct bounds = surface->GetRect();
					const auto lines = CameoLines(font, pType->UIName);
					const int step = font->InternalPTR->Lines;
					if (step > 0)
					{
						int yy = offset.Y;
						for (auto it = lines.rbegin(); it != lines.rend(); ++it, yy -= step)
						{
							if (yy < 0)
								break;
							if (yy + font->InternalPTR->FontHeight > 48)
								continue;
							Point2D anchor { x + 30 + offset.X, y + yy };
							surface->DrawTextA(it->c_str(), &bounds, &anchor,
								Drawing::RGB_To_Int(255, 255, 255), 0,
								TextPrintType::FullShadow | TextPrintType::Center);
						}
					}
				}
			}
		}
	}

	// Replay overwritten TEST BL,BL / JZ / XOR ECX,ECX explicitly.
	// Both destinations overwrite flags before using them.
	if (!(R->EBX<DWORD>() & 0xFF))
		return 0x6A9B4B;

	R->ECX(0);
	return 0x6A9B01;
}
