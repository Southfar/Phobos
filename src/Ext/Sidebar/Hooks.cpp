#include "Body.h"
#include "SWSidebar/SWSidebarClass.h"

#include <Ext/Side/Body.h>
#include <Ext/Rules/Body.h>
#include <Ext/TechnoType/Body.h>
#include <Drawing.h>
#include <Utilities/BitmapFont.h>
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
	const BitmapFont::Font* FindCameoFont(const char* name)
	{
		if (!*name || !_stricmp(name, "none"))
			return nullptr;
		if (!_stricmp(name, "default") || !std::strcmp(name, "6") ||
			!std::strcmp(name, "8") || !std::strcmp(name, "9"))
			name = "GAME.FNT";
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
				if (font)
				{
					const auto offset = pExt->CameoText_Offset.Get(rules->CameoText_Offset.Get());
					DrawCameoInscription(DSurface::Sidebar, *font, pType->UIName, x, y, offset);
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
