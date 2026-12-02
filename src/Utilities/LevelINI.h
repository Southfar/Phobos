#pragma once
#include <string>
#include <string_view>
#include <limits>
#include <cctype>
#include <cstring>

// Lexical normalization of level qualifiers, before the native INI reader
// splits the first equals sign. No whitespace variants are enumerated.
namespace LevelINI
{
	inline std::string_view Trim(std::string_view s)
	{
		while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
		while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
		return s;
	}
	inline bool Equal(std::string_view s, std::string_view t)
	{
		if (s.size() != t.size()) return false;
		for (size_t i = 0; i < s.size(); ++i)
			if (std::tolower(static_cast<unsigned char>(s[i])) != std::tolower(static_cast<unsigned char>(t[i]))) return false;
		return true;
	}
	inline bool Number(std::string_view& s, int& level)
	{
		if (s.empty() || s.front() < '0' || s.front() > '9') return false;
		int n = 0;
		while (!s.empty() && s.front() >= '0' && s.front() <= '9')
		{
			const int digit = s.front() - '0';
			if (n > ((std::numeric_limits<int>::max)() - digit) / 10) return false;
			n = n * 10 + digit;
			s.remove_prefix(1);
		}
		level = n;
		return true;
	}
	inline std::string Canonical(int level, std::string_view property)
	{
		return "Lv" + std::to_string(level) + "/" + std::string(Trim(property));
	}
	inline bool IconKey(std::string_view key, int& level)
	{
		if (key.size() < 3 || !Equal(key.substr(0,2), "Lv")) return false;
		key.remove_prefix(2);
		return Number(key,level) && level >= 1 && Equal(Trim(key),"/Icon");
	}
	// Scope is section-local. Explicit qualification is independent of scope.
	// Other scoped keys are normalized as well, but not interpreted as root
	// attributes. Only Icon is consumed by this iteration.
	inline std::string Normalize(std::string_view raw, int& scope)
	{
		auto line = Trim(raw.substr(0,raw.find(';')));
		if (line.empty()) return std::string(raw);
		if (line.front() == '[') { scope = 0; return std::string(raw); }
		const auto eq = line.find('=');
		if (eq == std::string_view::npos) return std::string(raw);
		const auto key = Trim(line.substr(0,eq));
		auto value = Trim(line.substr(eq+1));
		if (Equal(key,"Lv"))
		{
			int level = 0;
			if (!Number(value,level)) return std::string(raw);
			value = Trim(value);
			if (value.empty()) { scope = level; return "; level scope"; }
			if (level < 1 || value.front() != '/') return std::string(raw);
			value.remove_prefix(1);
			const auto assign = value.find('=');
			if (assign == std::string_view::npos) return std::string(raw);
			const auto prop = Trim(value.substr(0,assign));
			if (prop.empty()) return std::string(raw);
			return Canonical(level,prop) + "=" + std::string(Trim(value.substr(assign+1)));
		}
		if (scope > 0 && !key.empty())
		{
			// Already canonical keys do not acquire a second qualifier.
			int existing = 0;
			auto suffix = key;
			if (suffix.size() > 2 && Equal(suffix.substr(0,2),"Lv"))
			{
				suffix.remove_prefix(2);
				if (Number(suffix,existing) && !suffix.empty() && suffix.front()=='/')
					return std::string(raw);
			}
			return Canonical(scope,key) + "=" + std::string(value);
		}
		return std::string(raw);
	}
}
