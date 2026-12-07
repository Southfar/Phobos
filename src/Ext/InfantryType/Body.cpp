#include "Body.h"

#include <VocClass.h>
#include <sstream>
#include <limits>

namespace
{
	// Native InfantryTypeClass::Read_Sequence_INI (0x523D00) uses these
	// names in this order. Retain the native 42-slot array and serialization.
	constexpr const char* SequenceNames[] = {
		"Ready", "Guard", "Prone", "Walk", "FireUp", "Down", "Crawl", "Up", "FireProne",
		"Idle1", "Idle2", "Die1", "Die2", "Die3", "Die4", "Die5", "Tread", "Swim",
		"WetIdle1", "WetIdle2", "WetDie1", "WetDie2", "WetAttack", "Hover", "Fly", "Tumble",
		"FireFly", "Deploy", "Deployed", "DeployedFire", "DeployedIdle", "Undeploy", "Cheer",
		"Paradrop", "AirDeathStart", "AirDeathFalling", "AirDeathFinish", "Panic", "Shovel",
		"Carry", "SecondaryFire", "SecondaryProne"
	};
	static_assert(sizeof(SequenceNames) / sizeof(*SequenceNames) == 42);

	bool ParseRuleSequence(const char* value, SubSequenceStruct& sequence)
	{
		std::istringstream input(value);
		int start, count, stride;
		char comma1, comma2;
		if (!(input >> start >> comma1 >> count >> comma2 >> stride)
			|| comma1 != ',' || comma2 != ',' || start < 0 || count < 0 || stride < 0
			|| static_cast<long long>(start) + 7LL * stride + (count ? count - 1LL : 0LL)
				> (std::numeric_limits<int>::max)())
			return false;

		auto facing = static_cast<SequenceFacing>(-1);
		input >> std::ws;
		if (!input.eof())
		{
			char comma;
			std::string direction;
			if (!(input >> comma >> direction) || comma != ',')
				return false;
			constexpr const char* directions[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
			int index = 0;
			for (; index < 8; ++index)
				if (!_stricmp(direction.c_str(), directions[index])) break;
			if (index == 8) return false;
			facing = static_cast<SequenceFacing>(index);
			input >> std::ws;
			if (!input.eof()) return false;
		}

		sequence.StartFrame = start;
		sequence.CountFrames = count;
		sequence.FacingMultiplier = stride;
		sequence.Facing = facing;
		return true;
	}

	bool ParseRuleSequenceSounds(const char* value, SubSequenceStruct& sequence)
	{
		int frames[2] = {};
		int sounds[2] = { -1, -1 };
		int count = 0;
		std::string tokens(value);
		for (auto& ch : tokens)
			if (ch == ',') ch = ' ';
		std::istringstream input(tokens);
		if (_stricmp(value, "none"))
		{
			for (;;)
			{
				input >> std::ws;
				if (input.eof()) break;
				std::string sound;
				if (count == 2 || !(input >> frames[count] >> sound) || frames[count] < 0)
					return false;
				sounds[count] = VocClass::FindIndex(sound.c_str());
				if (sounds[count] < 0) return false;
				++count;
			}
			if (!count) return false;
		}
		sequence.SoundCount = count;
		sequence.Sound1StartFrame = frames[0];
		sequence.Sound1Index = sounds[0];
		sequence.Sound2StartFrame = frames[1];
		sequence.Sound2Index = sounds[1];
		return true;
	}

	void ApplyRuleSequences(CCINIClass* ini, const char* section, SequenceStruct& sequences)
	{
		for (int i = 0; i < 42; ++i)
		{
			char value[512] = {};
			auto& sequence = sequences.Sequences[i];
			const auto name = SequenceNames[i];
			if (ini->ReadString(section, name, "", value, sizeof(value)) > 0
				&& !ParseRuleSequence(value, sequence))
				Debug::INIParseFailed(section, name, value, "Expected start,count,stride[,facing]");

			const auto soundKey = std::string(name) + "Sounds";
			if (ini->ReadString(section, soundKey.c_str(), "", value, sizeof(value)) > 0
				&& !ParseRuleSequenceSounds(value, sequence))
				Debug::INIParseFailed(section, soundKey.c_str(), value, "Expected up to two frame,sound pairs or none");
		}
	}
}


InfantryTypeExt::ExtContainer InfantryTypeExt::ExtMap;

// =============================
// load / save

void InfantryTypeExt::LoadFromINIFile(CCINIClass* const pINI)
{
	TechnoTypeExt::LoadFromINIFile(pINI);

	auto pThis = this->OwnerObject();
	const char* pSection = pThis->ID;
	INI_EX exINI(pINI);

	// Native art loading has already populated Crawls. A rules definition wins;
	// an omitted definition preserves the native/art value for compatibility.
	pThis->Crawls = pINI->ReadBool(pSection, "Crawls", pThis->Crawls);

	// Native art sequences remain the fallback. An optional rules-level named
	// sequence overrides them, followed by direct (including inherited) keys.
	if (auto const sequences = pThis->Sequence)
	{
		char namedSequence[512] = {};
		if (pINI->ReadString(pSection, "Sequence", "", namedSequence, sizeof(namedSequence)) > 0)
			ApplyRuleSequences(pINI, namedSequence, *sequences);
		ApplyRuleSequences(pINI, pSection, *sequences);
	}

	this->Slaved_OwnerWhenMasterKilled.Read(exINI, pSection, "Slaved.OwnerWhenMasterKilled");
	this->SlavesFreeSound.Read(exINI, pSection, "SlavesFreeSound");
	this->NotHuman_RandomDeathSequence.Read(exINI, pSection, "NotHuman.RandomDeathSequence");
	this->DefaultDisguise.Read(exINI, pSection, "DefaultDisguise");
	this->ProneSpeed.Read(exINI, pSection, "ProneSpeed");
	this->InfantryAutoDeploy.Read(exINI, pSection, "InfantryAutoDeploy");

	const auto pArtINI = &CCINIClass::INI_Art;
	INI_EX exArtINI(pArtINI);
	auto pArtSection = pThis->ImageFile;

	this->ParseBurstFLHs(exArtINI, pArtSection, this->DeployedWeaponBurstFLHs, this->EliteDeployedWeaponBurstFLHs, "Deployed");
	this->ParseBurstFLHs(exArtINI, pArtSection, this->CrouchedWeaponBurstFLHs, this->EliteCrouchedWeaponBurstFLHs, "Prone");

	this->OnlyUseLandSequences.Read(exArtINI, pArtSection, "OnlyUseLandSequences");
	this->SecondaryFireSequenceLandOnly.Read(exArtINI, pArtSection, "SecondaryFireSequenceLandOnly");
	this->PronePrimaryFireFLH.Read(exArtINI, pArtSection, "PronePrimaryFireFLH");
	this->ProneSecondaryFireFLH.Read(exArtINI, pArtSection, "ProneSecondaryFireFLH");
	this->DeployedPrimaryFireFLH.Read(exArtINI, pArtSection, "DeployedPrimaryFireFLH");
	this->DeployedSecondaryFireFLH.Read(exArtINI, pArtSection, "DeployedSecondaryFireFLH");
}

template <typename T>
void InfantryTypeExt::Serialize(T& Stm)
{
	Stm
		.Process(this->Slaved_OwnerWhenMasterKilled)
		.Process(this->SlavesFreeSound)
		.Process(this->NotHuman_RandomDeathSequence)
		.Process(this->DefaultDisguise)
		.Process(this->ProneSpeed)
		.Process(this->OnlyUseLandSequences)
		.Process(this->SecondaryFireSequenceLandOnly)
		.Process(this->PronePrimaryFireFLH)
		.Process(this->ProneSecondaryFireFLH)
		.Process(this->DeployedPrimaryFireFLH)
		.Process(this->DeployedSecondaryFireFLH)
		.Process(this->CrouchedWeaponBurstFLHs)
		.Process(this->EliteCrouchedWeaponBurstFLHs)
		.Process(this->DeployedWeaponBurstFLHs)
		.Process(this->EliteDeployedWeaponBurstFLHs)
		.Process(this->InfantryAutoDeploy)
		;
}

void InfantryTypeExt::LoadFromStream(PhobosStreamReader& Stm)
{
	TechnoTypeExt::LoadFromStream(Stm);
	this->Serialize(Stm);
}

void InfantryTypeExt::SaveToStream(PhobosStreamWriter& Stm)
{
	TechnoTypeExt::SaveToStream(Stm);
	this->Serialize(Stm);
}

// =============================
// container

InfantryTypeExt::ExtContainer::ExtContainer() : Container("InfantryTypeClass") { }
InfantryTypeExt::ExtContainer::~ExtContainer() = default;

// =============================
// container hooks

DEFINE_HOOK(0x5236B3, InfantryTypeClass_CTOR, 0xA)
{
	GET(InfantryTypeClass*, pItem, ESI);

	InfantryTypeExt::ExtMap.Allocate(pItem);

	return 0;
}

// The extension chain is read at the end of each concrete type class's LoadFromINI,
// once every native field - inherited and own alike - has been parsed.
DEFINE_HOOK(0x52473F, InfantryTypeClass_LoadFromINI, 0x5)
{
	GET(InfantryTypeClass*, pItem, ESI);
	GET_STACK(CCINIClass*, pINI, 0xD0);

	if (auto const pExt = InfantryTypeExt::TryFetch(pItem))
		pExt->LoadFromINI(pINI);

	return 0;
}

// Late in every destructor body of the class, right before it chains into the
// base destructor: the last point where the extension is no longer used.
DEFINE_HOOK_AGAIN(0x524E90, InfantryTypeClass_DTOR, 0xE)
DEFINE_HOOK(0x523AF0, InfantryTypeClass_DTOR, 0xE)
{
	GET(InfantryTypeClass*, pItem, ESI);

	InfantryTypeExt::ExtMap.Remove(pItem);

	return 0;
}
