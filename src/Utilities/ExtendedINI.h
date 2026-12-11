#pragma once
#include <string>
#include <string_view>
#include <vector>
#include <cctype>
#include <limits>
#include "LevelINI.h"
#include "FrameSequences.h"

// Experimental, opt-in lexical grammar. No game objects or engine addresses here.
namespace ExtendedINI
{
	using LevelINI::Trim;
	using LevelINI::Equal;
	inline bool Starts(std::string_view s, std::string_view p)
	{
		return s.size() >= p.size() && Equal(s.substr(0, p.size()), p);
	}
	inline std::string CanonicalKey(std::string_view key)
	{
		// Native CRC lookup is case-sensitive. Normalize the explicitly supported
		// vocabulary here; do NOT case-fold filenames, arbitrary IDs or values.
		constexpr std::string_view known[] = {
			"Name", "Strength", "Health", "Speed", "Sight", "Ammo", "Owner",
			"PrimaryFireFLH", "SecondaryFireFLH", "C4", "Cloakable", "Crawls",
			"Crusher", "Crushable", "Fearless", "Scatters", "SelfHealing",
			"Explodes", "DefaultToGuardArea", "RadarInvisible", "Sensors",
			"VeteranAbilities", "EliteAbilities", "VeterancyLevel", "Icon", "Icon/Resource", "IconFont", "IconTextOffset",
			"Icon/Text/Font/Resource", "Icon/Text/Offset", "Image/Flat", "Flat", "DrawFlat",
			"Image", "Image/Resource", "HVA/Resource", "Prerequisite", "RequiredHouses", "ForbiddenHouses",
			"Primary", "Secondary", "Damage", "Warhead", "Projectile", "ROF",
			"$Inherits"
		};
		for (auto k : known)
			if (Equal(key, k)) return std::string(k);
		if(Starts(key,"Frames/"))
		{
			for(auto state:FrameSequences::Names)
			{
				const std::string prefix=std::string("Frames/")+state+"/";
				if(!Starts(key,prefix)) continue;
				for(auto field:{"Start","Count","Facings","Rate"})
					if(Equal(key,prefix+field)) return prefix+field;
				for(auto direction:FrameSequences::Directions)
					for(auto field:{"Start","Count","Rate"})
					{
						const auto k=prefix+"Facing/"+direction+"/"+field;
						if(Equal(key,k)) return k;
					}
			}
		}
		return std::string(key);
	}
	inline bool ValidKey(std::string_view key)
	{
		if (key.empty()) return false;
		for (unsigned char c : key)
			if (!(std::isalnum(c) || c == '_' || c == '.' || c == '$' || c == '/'))
				return false;
		return true;
	}
	struct Predicate
	{
		// field 0 = rank, field 1 = current health; rank 1/2/3 = rookie/veteran/elite.
		int Field = 0;
		// 0 equality, 1 inequality, 2 less, 3 less/equal, 4 greater, 5 greater/equal.
		int Op = 0;
		int Value = 0;
		bool Percent = false;
		bool Matches(int rank, int health, int maxHealth) const
		{
			const long long lhs = Field == 0 ? rank :
				Percent ? 100LL * health : health;
			const long long rhs = Percent ? 1LL * Value * maxHealth : Value;
			switch (Op)
			{
			case 0: return lhs == rhs;
			case 1: return lhs != rhs;
			case 2: return lhs < rhs;
			case 3: return lhs <= rhs;
			case 4: return lhs > rhs;
			case 5: return lhs >= rhs;
			default: return false;
			}
		}
	};
	inline bool ParsePredicate(std::string_view s, Predicate& result)
	{
		s = Trim(s);
		Predicate p;
		if (Starts(s, "VeterancyLevel")) s.remove_prefix(14);
		else if (Starts(s, "Health")) { p.Field = 1; s.remove_prefix(6); }
		else if (Starts(s, "Strength")) { p.Field = 1; s.remove_prefix(8); }
		else return false;
		s = Trim(s);
		constexpr std::string_view ops[] = { "!=", "<=", ">=", "=", "<", ">" };
		constexpr int codes[] = { 1, 3, 5, 0, 2, 4 };
		bool found = false;
		for (size_t i = 0; i < 6; ++i)
			if (Starts(s, ops[i])) { p.Op = codes[i]; s.remove_prefix(ops[i].size()); found = true; break; }
		if (!found) return false;
		s = Trim(s);
		if (!LevelINI::Number(s, p.Value)) return false;
		s = Trim(s);
		if (s == "%") { p.Percent = true; s = {}; }
		if (!s.empty() || (p.Field == 0 && (p.Percent || p.Value < 1)) ||
			(p.Percent && p.Value > 100)) return false;
		result = p;
		return true;
	}
	// Conditional Strength is a current-HP assignment, not a type maximum.
	inline bool ParseStrengthValue(std::string_view value, int& amount, bool& percent)
	{
		value = Trim(value);
		if (!LevelINI::Number(value, amount) || amount <= 0) return false;
		value = Trim(value);
		percent = value == "%";
		return percent ? amount <= 100 : value.empty();
	}
	inline int ResolveStrengthValue(int amount, bool percent, int maxHP)
	{
		if (maxHP <= 0 || amount <= 0) return 0;
		const long long hp = percent ? 1LL * maxHP * amount / 100 : amount;
		return hp < 1 ? 1 : hp > maxHP ? maxHP : static_cast<int>(hp);
	}
	struct Statement
	{
		std::string Key;
		std::string Value;
	};
	inline bool ParseStatements(std::string_view line, std::vector<Statement>& out)
	{
		std::vector<Statement> parsed;
		size_t start = 0;
		int depth = 0;
		bool quoted = false;
		auto emit = [&](std::string_view s)
		{
			s = Trim(s);
			if (s.empty()) return false;
			if (s.front() == '(' && s.back() == ')')
				s = Trim(s.substr(1, s.size() - 2));
			const auto eq = s.find('=');
			std::string_view key, value;
			if (eq == std::string_view::npos)
			{
				value = "1";
				if (!s.empty() && (s.front() == '+' || s.front() == '-'))
				{
					if (s.front() == '-') value = "0";
					s.remove_prefix(1);
				}
				key = Trim(s);
			}
			else
			{
				key = Trim(s.substr(0, eq));
				value = Trim(s.substr(eq + 1));
				if (value.empty()) return false; // native empty assignment is not a stored value
				if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
					value = value.substr(1, value.size() - 2);
				if (value.empty()) return false;
			}
			if (!ValidKey(key) || value.find(';') != std::string_view::npos) return false;
			parsed.push_back({ CanonicalKey(key), std::string(value) });
			return true;
		};
		for (size_t i = 0; i < line.size(); ++i)
		{
			const char ch = line[i];
			if (ch == '"') quoted = !quoted;
			if (quoted) continue;
			if (ch == '(') ++depth;
			else if (ch == ')') { if (--depth < 0) return false; }
			else if (depth == 0 && ch == ',')
			{
				if (!emit(line.substr(start, i - start))) return false;
				start = i + 1;
			}
			else if (depth == 0 && ch == ';')
			{
				line = line.substr(0, i);
				break;
			}
		}
		if (quoted || depth != 0 || !emit(line.substr(start))) return false;
		out = std::move(parsed);
		return true;
	}
	// Indentation is significant only inside question-header blocks. Tabs advance
	// to the next four-column stop so mixed indentation is deterministic.
	inline int Indentation(std::string_view raw)
	{
		int column = 0;
		for (char c : raw)
		{
			if (c == ' ') ++column;
			else if (c == '\t') column += 4 - column % 4;
			else break;
		}
		return column;
	}
	struct State
	{
		bool Enabled = false;
		bool InSection = false;
		int RejectedLegacyDepth = 0;
		int QuestionIndent = -1;
		int RejectedIndent = -1;
		bool ValidQuestion = false;
		Predicate Guard;
		int Ordinal = 0;

		// Empty result means consume line as a comment. Errors never leak a guarded
		// assignment into the root section.
		std::vector<std::string> Expand(std::string_view raw, std::string& error)
		{
			auto line = Trim(raw);
			if (!InSection && Equal(line, "; @ExtendedINI"))
			{
				Enabled = true;
				return { std::string(raw) };
			}
			if (!line.empty() && line.front() == '[')
			{
				if (RejectedLegacyDepth) error = "obsolete IF block ended at section boundary";
				InSection = true;
				RejectedLegacyDepth = Ordinal = 0;
				QuestionIndent = RejectedIndent = -1;
				ValidQuestion = false;
				return { std::string(raw) };
			}
			if (!Enabled || !InSection || line.empty() || line.front() == ';')
				return { std::string(raw) };

			// Control lines allow normal trailing comments.
			auto control = Trim(line.substr(0, line.find(';')));
			const int indent = Indentation(raw);
			if (QuestionIndent >= 0 && indent <= QuestionIndent)
			{
				QuestionIndent = RejectedIndent = -1;
				ValidQuestion = false;
			}
			if (RejectedIndent >= 0 && indent <= RejectedIndent)
				RejectedIndent = -1;
			const bool legacyStart = Starts(control, "IF") && control.size() > 2 &&
				std::isspace(static_cast<unsigned char>(control[2]));
			// Reject obsolete IF blocks wholesale, including unindented bodies.
			// This is error recovery, not a second supported conditional grammar.
			if (legacyStart)
			{
				++RejectedLegacyDepth;
				error = "IF/THEN is obsolete; use ? and indentation";
				return {};
			}
			if (Equal(control, "ENDIF"))
			{
				if (RejectedLegacyDepth) --RejectedLegacyDepth;
				else error = "obsolete ENDIF without IF";
				return {};
			}
			if (RejectedLegacyDepth) return {};
			if (!control.empty() && control.front() == '?')
			{
				if (QuestionIndent >= 0)
				{
					if (RejectedIndent < 0) RejectedIndent = indent;
					error = "nested predicates are not implemented";
					return {};
				}
				QuestionIndent = indent;
				ValidQuestion = ParsePredicate(Trim(control.substr(1)), Guard);
				if (!ValidQuestion) error = "unsupported or invalid ? predicate";
				return {};
			}
			if (QuestionIndent >= 0 && (!ValidQuestion || RejectedIndent >= 0)) return {};
			std::vector<Statement> stmts;
			if (!ParseStatements(line, stmts))
			{
				error = "invalid statement (parenthesize comma-valued assignments)";
				return {};
			}
			std::vector<std::string> result;
			for (const auto& s : stmts)
			{
				if (QuestionIndent < 0) { result.push_back(s.Key + "=" + s.Value); continue; }
				// Until more attributes have instance-level resolvers, reject them
				// rather than accidentally alter the shared TechnoType.
				if (Equal(s.Key, "Strength"))
				{
					int amount = 0;
					bool percent = false;
					if (!ParseStrengthValue(s.Value, amount, percent))
					{
						error = "invalid conditional Strength (positive integer or 1..100%)";
						continue;
					}
					result.push_back("Conditional.Strength." + std::to_string(Ordinal++) + "=" +
						std::to_string(Guard.Field) + "," + std::to_string(Guard.Op) + "," +
						std::to_string(Guard.Value) + "," + std::to_string(Guard.Percent) + "," +
						std::to_string(amount) + "," + std::to_string(percent));
					continue;
				}
				if (!Equal(s.Key, "Scatters"))
				{
					error = "conditional blocks currently support Scatters and Strength only";
					continue;
				}
				bool value;
				if (Equal(s.Value,"1") || Equal(s.Value,"yes") || Equal(s.Value,"true")) value = true;
				else if (Equal(s.Value,"0") || Equal(s.Value,"no") || Equal(s.Value,"false")) value = false;
				else { error = "invalid conditional Scatters value"; continue; }
				result.push_back("Conditional.Scatters." + std::to_string(Ordinal++) + "=" +
					std::to_string(Guard.Field) + "," + std::to_string(Guard.Op) + "," +
					std::to_string(Guard.Value) + "," + std::to_string(Guard.Percent) + "," +
					std::to_string(value));
			}
			return result;
		}
	};
}
