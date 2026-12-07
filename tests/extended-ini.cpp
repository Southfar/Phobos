#include "../src/Utilities/ExtendedINI.h"
#include <cassert>

int main()
{
	using namespace ExtendedINI;
	State s;
	std::string error;
	auto expand = [&](std::string_view line) {
		error.clear();
		return s.Expand(line, error);
	};
	expand("; @ExtendedINI");
	expand("[OTTO]");
	auto lines = expand("Name = Otto, Strength = 50, Speed = 5");
	assert(lines.size() == 3 && lines[0] == "Name=Otto" && lines[2] == "Speed=5");
	lines = expand("(Owner = HRE, Germans, Saxons), c4, -CLOAKABLE");
	assert(lines.size() == 3 && lines[0] == "Owner=HRE, Germans, Saxons" &&
		lines[1] == "C4=1" && lines[2] == "Cloakable=0");
	lines = expand("Name = \"Otto, King\", Scatters");
	assert(lines.size() == 2 && lines[0] == "Name=Otto, King");
	expand("if veterancylevel = 2 then");
	lines = expand("Scatters");
	assert(lines.size() == 1 && lines[0] == "Conditional.Scatters.0=0,0,2,0,1");
	lines = expand("Speed = 8");
	assert(lines.empty() && !error.empty());
	expand("ENDIF");
	lines = expand("IF Health <= 25% THEN");
	lines = expand("-Scatters");
	assert(lines.size() == 1 && lines[0] == "Conditional.Scatters.1=1,3,25,1,0");
	expand("ENDIF");
	Predicate p;
	assert(ParsePredicate("VeterancyLevel = 2", p));
	assert(p.Matches(2,50,100) && !p.Matches(3,50,100));
	assert(ParsePredicate("Health <= 25%", p));
	assert(p.Matches(1,25,100) && !p.Matches(1,26,100));
	State legacy;
	assert(legacy.Expand("[OTTO]", error).size() == 1);
	assert(legacy.Expand("Owner=HRE,Germans", error)[0] == "Owner=HRE,Germans");
}
