#pragma once
#include <Utilities/TemplateDef.h>
#include <Utilities/LevelINI.h>
#include <CCINIClass.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace CameoLayers
{
	enum class Kind : int { Color, Opacity, Image, Offset, Row, Column, RowOpacity, ColumnOpacity };
	struct Entry
	{
		int Layer = -1, Index = 0, Level = 1;
		Kind Property = Kind::Opacity;
		int A = 0, B = 0, C = 0;
		std::string Image;
		template<class T> bool Serialize(T& s)
		{
			return s.Process(Layer).Process(Index).Process(Property)
				.Process(A).Process(B).Process(C).Process(Image).Process(Level).Success();
		}
		bool Load(PhobosStreamReader& s, bool) { return Serialize(s); }
		bool Save(PhobosStreamWriter& s) const { return const_cast<Entry*>(this)->Serialize(s); }
	};

	inline bool Number(const char*& p, int& n, int max)
	{
		if (!std::isdigit(static_cast<unsigned char>(*p)))
			return false;
		n = 0;
		while (std::isdigit(static_cast<unsigned char>(*p)))
		{
			n = n * 10 + (*p++ - '0');
			if (n > max)
				return false;
		}
		return true;
	}

	inline bool ParseKey(const char* key, Entry& e)
	{
		std::string_view qualified(key);
		const auto prefix = LevelINI::Qualifier;
		if (qualified.size() >= prefix.size() &&
			LevelINI::Equal(qualified.substr(0, prefix.size()), prefix))
		{
			qualified.remove_prefix(prefix.size());
			if (!LevelINI::Number(qualified, e.Level) || e.Level < 1 ||
				qualified.empty() || qualified.front() != '/')
				return false;
			qualified.remove_prefix(1);
			key = qualified.data();
		}
		if (!_strnicmp(key, "IconOverlay", 11) || !_strnicmp(key, "CameoOverlay", 12))
		{
			key += !_strnicmp(key, "IconOverlay", 11) ? 11 : 12;
			if (!Number(key, e.Layer, 255) || *key++ != '.')
				return false;
		}
		else if (!_strnicmp(key, "Icon.", 5))
			key += 5;
		else if (!_strnicmp(key, "Cameo.", 6))
			key += 6;
		else
			return false;

		if (!_stricmp(key, "Color")) e.Property = Kind::Color;
		else if (!_stricmp(key, "Opacity")) e.Property = Kind::Opacity;
		else if (e.Layer >= 0 && !_stricmp(key, "Image")) e.Property = Kind::Image;
		else if (e.Layer >= 0 && !_stricmp(key, "Offset")) e.Property = Kind::Offset;
		else
		{
			bool row = !_strnicmp(key, "Row", 3);
			if (row) key += 3;
			else if (!_strnicmp(key, "Column", 6)) key += 6;
			else return false;
			if (!Number(key, e.Index, 2047))
				return false;
			if (!*key) e.Property = row ? Kind::Row : Kind::Column;
			else if (!_stricmp(key, ".Opacity"))
				e.Property = row ? Kind::RowOpacity : Kind::ColumnOpacity;
			else return false;
		}
		return true;
	}

	inline bool ParseValue(const char* p, Entry& e)
	{
		char extra = 0;
		switch (e.Property)
		{
		case Kind::Color:
			if (!_stricmp(p, "none") || !_stricmp(p, "<none>"))
			{
				e.A = -1;
				return true;
			}
			return sscanf_s(p, " %d , %d , %d %c", &e.A, &e.B, &e.C, &extra, 1u) == 3
				&& e.A >= 0 && e.A <= 255 && e.B >= 0 && e.B <= 255 && e.C >= 0 && e.C <= 255;
		case Kind::Image:
			e.Image = (!_stricmp(p, "none") || !_stricmp(p, "<none>")) ? "" : p;
			return true;
		case Kind::Offset:
		case Kind::Row:
		case Kind::Column:
			return sscanf_s(p, " %d , %d %c", &e.A, &e.B, &extra, 1u) == 2
				&& e.A >= -2048 && e.A <= 2048 && e.B >= -2048 && e.B <= 2048;
		default:
			char* end = nullptr;
			double v = std::strtod(p, &end);
			if (end == p || !std::isfinite(v))
				return false;
			while (std::isspace(static_cast<unsigned char>(*end))) ++end;
			if (*end == '%') { v /= 100.0; ++end; }
			while (std::isspace(static_cast<unsigned char>(*end))) ++end;
			if (*end || v < 0.0 || v > 1.0)
				return false;
			e.A = static_cast<int>(v * 255.0 + 0.5);
			return true;
		}
	}

	struct Config
	{
		std::vector<Entry> Entries;
		void Read(CCINIClass* ini, const char* section)
		{
			const int count = ini->GetKeyCount(section);
			for (int i = 0; i < count; ++i)
			{
				const char* key = ini->GetKeyName(section, i);
				Entry e;
				if (!key || !ParseKey(key, e))
					continue;
				char value[256] {};
				if (!ini->ReadString(section, key, "", value) || !ParseValue(value, e))
				{
					Debug::Log("[CameoLayers] Invalid [%s]%s=%s\n", section, key, value);
					continue;
				}
				auto old = std::find_if(Entries.begin(), Entries.end(), [&](const Entry& a) {
					return a.Level == e.Level && a.Layer == e.Layer && a.Index == e.Index && a.Property == e.Property;
				});
				if (old == Entries.end()) Entries.push_back(std::move(e));
				else *old = std::move(e);
			}
		}
		bool Load(PhobosStreamReader& s, bool) { return s.Process(Entries).Success(); }
		bool Save(PhobosStreamWriter& s) const { return s.Process(Entries).Success(); }
	};

	struct Line
	{
		int Start = -2048, End = 2048, Opacity = -1;
	};

	struct Layer
	{
		int Red = -1, Green = 0, Blue = 0, Opacity = -1;
		int X = 0, Y = 0;
		std::string Image;
		std::map<int, Line> Rows, Columns;
		bool RowAlpha = false, ColumnAlpha = false;

		void Apply(const Entry& e)
		{
			switch (e.Property)
			{
			case Kind::Color: Red=e.A; Green=e.B; Blue=e.C; break;
			case Kind::Opacity: Opacity=e.A; break;
			case Kind::Image: Image=e.Image; break;
			case Kind::Offset: X=e.A; Y=e.B; break;
			case Kind::Row: Rows[e.Index].Start=e.A; Rows[e.Index].End=e.B; break;
			case Kind::Column: Columns[e.Index].Start=e.A; Columns[e.Index].End=e.B; break;
			case Kind::RowOpacity: Rows[e.Index].Opacity=e.A; RowAlpha=true; break;
			case Kind::ColumnOpacity: Columns[e.Index].Opacity=e.A; ColumnAlpha=true; break;
			}
		}

		int Alpha(int x, int y, bool base) const
		{
			const bool sparse = !base && Image.empty();
			const auto r=Rows.find(y), c=Columns.find(x);
			if (r!=Rows.end() && (x<r->second.Start || x>r->second.End)) return 0;
			if (c!=Columns.end() && (y<c->second.Start || y>c->second.End)) return 0;
			const int ra = r!=Rows.end() && r->second.Opacity>=0 ? r->second.Opacity : (sparse && RowAlpha ? 0 : 255);
			const int ca = c!=Columns.end() && c->second.Opacity>=0 ? c->second.Opacity : (sparse && ColumnAlpha ? 0 : 255);
			const int a = Opacity>=0 ? Opacity : (sparse && !RowAlpha && !ColumnAlpha ? 0 : 255);
			return (a*ra*ca+32512)/65025;
		}
	};

	using Stack = std::map<int, Layer>;
	inline Stack Resolve(const Config& global, const Config& local, int level = 1)
	{
		Stack stack;
		std::map<int, std::vector<const Entry*>> levels;
		const auto collect = [&](const Config& config)
		{
			for (const auto& e : config.Entries)
				if (e.Level <= level)
					levels[e.Level].push_back(&e);
		};
		// Within each rank, the local definition overrides the global one.
		collect(global);
		collect(local);
		for (const auto& rank : levels)
			for (const auto e : rank.second)
				stack[e->Layer].Apply(*e);
		return stack;
	}

	// Called from the existing pre-artwork hook; no sidebar layout changes.
	void Begin(TechnoTypeClass* type, int x, int y);
}
