#include "../src/Utilities/FrameSequences.h"
#include <cassert>
#include <map>
int main()
{
	using namespace FrameSequences;
	Specs s {};
	std::map<std::string,std::string> keys {
		{"Frames/Walk/Start","0"},{"Frames/Walk/Count","4"},{"Frames/Walk/Facings","8"},
		{"Frames/Walk/Facing/N/Start","0"},{"Frames/Walk/Facing/NE/Start","6"},
		{"Frames/Walk/Facing/S/Start","28"},{"Frames/Walk/Facing/SW/Start","36"},
		{"Frames/Walk/Facing/W/Rate","3"},{"Frames/Move/Count","5"}
	};
	ReadLayer(s,[&](const auto& k){auto i=keys.find(k);return i==keys.end()?std::string{}:i->second;},
		[](const auto&,const auto&){assert(false);});
	auto d=Empty();
	assert(Resolve(d,3,s[3],0,0,8,-1));
	const int expected[]={0,6,12,18,28,36,44,52};
	for(int i=0;i<8;++i) assert(Get(d,3,i).Start==expected[i]);
	assert(Get(d,3,6).Rate==3 && Get(d,3,6).Count==4);
	assert(Resolve(d,Move,s[Move],12,1,1,2));
	assert(Get(d,Move,5).Start==12 && Get(d,Move,5).Count==5);
	Spec gap;gap.Present=true;gap.General.Count=4;gap.Facings=8;
	gap.Direction[0].Start=0;gap.Direction[2].Start=12;
	assert(Resolve(d,3,gap,0,4,8,2));assert(Get(d,3,3).Start==18);
}
