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
	// New notation: indentation, sibling conditions, comments, and dedent.
	lines = expand("? VeterancyLevel = 2 ; comment");
	assert(lines.empty() && error.empty());
	lines = expand("    Scatters");
	assert(lines.size() == 1 && lines[0] == "Conditional.Scatters.2=0,0,2,0,1");
	expand("; unindented comment must not close the block");
	expand("");
	lines = expand("    -Scatters");
	assert(lines.size() == 1 && lines[0] == "Conditional.Scatters.3=0,0,2,0,0");
	expand("? Strength <= 20%");
	lines = expand("\t-Scatters");
	assert(lines.size() == 1 && lines[0] == "Conditional.Scatters.4=1,3,20,1,0");
	lines = expand("Speed = 7");
	assert(lines.size() == 1 && lines[0] == "Speed=7");
	// Unsupported predicates and nested bodies never leak into root.
	expand("? Courage = 10");
	assert(!error.empty());
	assert(expand("    Scatters").empty());
	assert(expand("Scatters")[0] == "Scatters=1");
	expand("? Health <= 50%");
	expand("    ? VeterancyLevel = 2");
	assert(!error.empty());
	assert(expand("        Scatters").empty());
	lines = expand("    -Scatters");
	assert(lines.size() == 1 && lines[0] == "Conditional.Scatters.5=1,3,50,1,0");
	lines = expand("    Speed = 3");
	assert(lines.empty() && !error.empty());
	expand("[NEW]");
	assert(expand("Scatters")[0] == "Scatters=1");
	// Header itself may be indented, with deeper body and matching dedent.
	expand("    ? Strength = 20%");
	lines = expand("        Scatters");
	assert(lines.size() == 1 && lines[0] == "Conditional.Scatters.0=1,0,20,1,1");
	assert(expand("    Speed=4")[0] == "Speed=4");
	// Mixing the two block styles is not supported, but legacy syntax remains valid.
	expand("IF Health <= 25% THEN");
	expand("    ? VeterancyLevel = 2");
	assert(!error.empty());
	assert(expand("        Scatters").empty());
	expand("ENDIF");
	assert(expand("Scatters")[0] == "Scatters=1");
	Predicate p;
	assert(ParsePredicate("VeterancyLevel = 2", p));
	assert(p.Matches(2,50,100) && !p.Matches(3,50,100));
	assert(ParsePredicate("Health <= 25%", p));
	assert(p.Matches(1,25,100) && !p.Matches(1,26,100));
	assert(ParsePredicate("Strength = 20%", p));
	assert(p.Matches(1,20,100) && !p.Matches(1,21,100));
	State legacy;
	assert(legacy.Expand("[OTTO]", error).size() == 1);
	assert(legacy.Expand("Owner=HRE,Germans", error)[0] == "Owner=HRE,Germans");
}
