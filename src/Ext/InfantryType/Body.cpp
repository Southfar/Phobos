#include "Body.h"

#include <VocClass.h>
#include <sstream>
#include <limits>
#include <Memory.h>
#include <Utilities/FrameSequences.h>

void InstallInfantryFramePresentation();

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

	// Native constructor normally allocates the table even with no ART entry.
	// Retain that ownership convention if an unusual load path leaves it null.
	if (!pThis->Sequence)
	{
		pThis->Sequence = static_cast<SequenceStruct*>(YRMemory::AllocateChecked(sizeof(SequenceStruct)));
		*pThis->Sequence = {};
		for(auto& seq:pThis->Sequence->Sequences)
		{
			seq.Facing=static_cast<SequenceFacing>(-1);
			seq.Sound1Index=seq.Sound2Index=-1;
		}
	}
	auto& sequences=*pThis->Sequence;
	FrameSequences::Specs specs {};
	auto readFrames=[&](CCINIClass* ini,const char* section)
	{
		FrameSequences::ReadLayer(specs,[&](const std::string& key)
		{
			char value[512] {};
			ini->ReadString(section,key.c_str(),"",value,sizeof(value));
			return std::string(value);
		},[&](const std::string& key,const std::string& value)
		{
			Debug::INIParseFailed(section,key.c_str(),value.c_str(),"Invalid Frames attribute");
		});
	};
	// Image/Resource changes the graphical resource, not the native ImageFile.
	// Consult the explicitly nominated SHP's basename as an ART section first,
	// before applying named and direct RULES overrides.
	if(!this->ExplicitImageResource.empty())
	{
		auto stem=this->ExplicitImageResource;
		const auto slash=stem.find_last_of("/\\:");
		if(slash!=std::string::npos) stem.erase(0,slash+1);
		const auto dot=stem.find_last_of('.');
		if(dot!=std::string::npos) stem.resize(dot);
		auto art=&CCINIClass::INI_Art;
		char artSequence[512] {};
		if(art->ReadString(stem.c_str(),"Sequence","",artSequence,sizeof(artSequence))>0)
		{
			ApplyRuleSequences(art,artSequence,sequences);
			readFrames(art,artSequence);
			Debug::Log("[Frames][%s] Explicit resource ART sequence %s (%s)\n",pSection,artSequence,stem.c_str());
		}
		pThis->FireUp=art->ReadInteger(stem.c_str(),"FireUp",pThis->FireUp);
		pThis->FireProne=art->ReadInteger(stem.c_str(),"FireProne",pThis->FireProne);
		pThis->SecondaryFire=art->ReadInteger(stem.c_str(),"SecondaryFire",pThis->SecondaryFire);
		pThis->SecondaryProne=art->ReadInteger(stem.c_str(),"SecondaryProne",pThis->SecondaryProne);
		readFrames(art,stem.c_str());
	}
	char namedSequence[512] {};
	if(pINI->ReadString(pSection,"Sequence","",namedSequence,sizeof(namedSequence))>0)
	{
		ApplyRuleSequences(pINI,namedSequence,sequences);
		readFrames(pINI,namedSequence);
	}
	ApplyRuleSequences(pINI,pSection,sequences);
	readFrames(pINI,pSection);
	this->FrameDefinitions=FrameSequences::Empty();
	for(int i=0;i<FrameSequences::StateCount;++i)
	{
		const auto* native=i<42?&sequences.Sequences[i]:nullptr;
		if(!specs[i].Present) continue;
		if(!FrameSequences::Resolve(this->FrameDefinitions,i,specs[i],
			native?native->StartFrame:0,native?native->CountFrames:1,
			native&&native->FacingMultiplier>0?8:1,-1))
		{
			Debug::Log("[Frames][%s] Rejected sequence %s\n",pSection,FrameSequences::Names[i]);
			continue;
		}
	}
	// The native action system still requires a positive count for available
	// animations. Preserve its simulation timing and sound data; the renderer
	// supplies the arbitrary facing offsets and optional visual cadence.
	for(int i=0;i<42;++i)
	{
		auto& native=sequences.Sequences[i];
		int state=i;
		if(!FrameSequences::Defined(this->FrameDefinitions,i) &&
			native.CountFrames==0 && FrameSequences::MovingState(i))
			state=FrameSequences::Move;
		if(FrameSequences::Defined(this->FrameDefinitions,state))
		{
			const auto f=FrameSequences::Get(this->FrameDefinitions,state,0);
			native.StartFrame=f.Start;
			native.CountFrames=f.Count;
			// The independent presentation hook handles offsets; keep the native
			// fallback bounded to the first orientation.
			native.FacingMultiplier=0;
			if(state!=i)
				std::copy_n(this->FrameDefinitions.begin()+state*FrameSequences::SlotSize,
					FrameSequences::SlotSize,this->FrameDefinitions.begin()+i*FrameSequences::SlotSize);
		}
	}
	if(std::any_of(specs.begin(),specs.end(),[](const auto& s){return s.Present;}))
		InstallInfantryFramePresentation();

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
		.Process(this->FrameDefinitions)
		;
}

void InfantryTypeExt::LoadFromStream(PhobosStreamReader& Stm)
{
	TechnoTypeExt::LoadFromStream(Stm);
	this->Serialize(Stm);
	if(std::any_of(this->FrameDefinitions.begin(),this->FrameDefinitions.end(),[](int v){return v!=0;}))
		InstallInfantryFramePresentation();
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
