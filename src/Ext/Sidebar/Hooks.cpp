#include "Body.h"
#include "SWSidebar/SWSidebarClass.h"

#include <Ext/Side/Body.h>
#include <Ext/Rules/Body.h>
#include <Ext/TechnoType/Body.h>
#include <Drawing.h>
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

// Experimental dynamic inscriptions for the normal production strip.
// The vanilla routine initializes [ESP+34h] to null per slot, then stores
// the resolved TechnoType there. ESI/EBP are the cameo's top-left coordinates.
// This site follows the base cameo/disabled tint and precedes later overlays.
DEFINE_HOOK(0x6A9AFB, StripClass_Draw_DynamicCameoText, 0x6)
{
	GET_STACK(TechnoTypeClass*, pType, 0x34);
	GET(const int, x, ESI);
	GET(const int, y, EBP);

	static unsigned int samples = 0;
	const bool trace = samples < 64;
	if (trace)
	{
		++samples;
		Debug::Log("[CameoText diagnostic v2] Draw hit %u type=%p x=%d y=%d global=%d\n", samples, static_cast<void*>(pType), x, y, RulesExt::Global()->CameoText ? 1 : 0);
	}

	if (pType && pType->UIName && pType->UIName[0])
	{
		const auto pExt = TechnoTypeExt::Fetch(pType);
		const bool enabled = pExt && pExt->CameoText.Get(RulesExt::Global()->CameoText);
		if (trace)
			Debug::Log("[CameoText diagnostic v2] ID=%s name=%ls ext=%p enabled=%d\n", pType->ID, pType->UIName, static_cast<void*>(pExt), enabled ? 1 : 0);
		if (enabled)
		{
			auto surface = DSurface::Sidebar;
			RectangleStruct bounds = surface->GetRect();
			if (trace)
				Debug::Log("[CameoText diagnostic v2] DrawTextA bounds=%d,%d,%d,%d\n", bounds.X, bounds.Y, bounds.Width, bounds.Height);
			const auto rules = RulesExt::Global();
			const auto offset = pExt->CameoText_Offset.Get(rules->CameoText_Offset.Get());
			const int font = pExt->CameoText_Font.Get(rules->CameoText_Font.Get());
			const auto fontFlag = font == 9 ? TextPrintType::Efnt
				: font == 6 ? TextPrintType::Point6Grad : TextPrintType::Point8;
			Point2D textLoc { x + 30 + offset.X, y + offset.Y };
			const auto printType = TextPrintType::FullShadow | fontFlag | TextPrintType::Center;
			if (trace)
				Debug::Log("[CameoText layout] origin=%d,%d offset=%d,%d font=%d anchor=%d,%d\n", x, y, offset.X, offset.Y, font == 9 ? 9 : font == 6 ? 6 : 8, textLoc.X, textLoc.Y);
			surface->DrawTextA(pType->UIName, &bounds, &textLoc,
				Drawing::RGB_To_Int(255, 255, 255), 0, printType);
			if (trace)
				Debug::Log("[CameoText diagnostic v2] DrawTextA returned\n");
		}
	}

	// Replay overwritten TEST BL,BL / JZ / XOR ECX,ECX explicitly.
	// Both destinations overwrite flags before using them.
	if (!(R->EBX<DWORD>() & 0xFF))
		return 0x6A9B4B;

	R->ECX(0);
	return 0x6A9B01;
}
