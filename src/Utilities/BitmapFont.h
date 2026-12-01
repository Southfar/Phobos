#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// Engine-independent decoded glyphs. Zero is transparent; 1 is foreground;
// 2/3 are the original WWFont outline indices; other palette indices survive
// decoding for future palette/gradient support.
namespace BitmapFont
{
	struct Glyph
	{
		int Width = 0;
		int Height = 0;
		int Y = 0;
		std::vector<uint8_t> Pixels;
	};

	struct Font
	{
		int Height = 0;
		int LineHeight = 0;
		int Spacing = 1;
		bool EmbeddedOutline = false;
		std::vector<Glyph> Glyphs;
		std::vector<int> Map = std::vector<int>(65536, -1);

		const Glyph* Find(uint32_t cp) const
		{
			int index = cp < Map.size() ? Map[cp] : -1;
			if (index < 0)
				index = Map['?'];
			return index < 0 ? nullptr : &Glyphs[index];
		}

		int Advance(uint32_t cp) const
		{
			const auto glyph = Find(cp);
			return glyph ? glyph->Width + Spacing : Height / 2 + Spacing;
		}
	};

	inline uint16_t U16(const std::vector<uint8_t>& b, size_t p)
	{
		return static_cast<uint16_t>(b[p] | (uint16_t(b[p + 1]) << 8));
	}

	inline uint32_t U32(const std::vector<uint8_t>& b, size_t p)
	{
		return uint32_t(U16(b, p)) | (uint32_t(U16(b, p + 2)) << 16);
	}

	inline bool Span(size_t size, size_t start, size_t count)
	{
		return start <= size && count <= size - start;
	}

	inline uint32_t CP1252(unsigned int c)
	{
		static constexpr uint16_t Special[] = {
			0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
			0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
			0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
			0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178
		};
		return c >= 0x80 && c < 0xA0 ? Special[c - 0x80] : c;
	}

	// TS WWFont v4 (8-bit indices); also handles the 4-bit storage variant
	// with the same table layout, not older unrelated FNT formats.
	inline bool DecodeWWFont(const std::vector<uint8_t>& b, Font& f)
	{
		if (b.size() < 20 || b.size() > 65535 || U16(b, 0) != b.size() ||
			(b[2] != 2 && b[2] != 0) || b[3] != 0)
			return false;
		const bool indexed8 = b[2] == 2;
		const size_t info = U16(b, 4), offsets = U16(b, 6);
		const size_t widths = U16(b, 8), data = U16(b, 10), heights = U16(b, 12);
		if (!Span(b.size(), info, 6) || offsets < info + 6 ||
			widths <= offsets || (widths - offsets) % 2)
			return false;
		const size_t count = (widths - offsets) / 2;
		if (!count || count > 256 || !Span(b.size(), widths, count) ||
			!Span(b.size(), heights, count * 2) || data > b.size())
			return false;
		const int height = b[info + 4], maxWidth = b[info + 5];
		if (!height || !maxWidth)
			return false;
		f.Height = f.LineHeight = height;
		f.EmbeddedOutline = true;
		f.Glyphs.reserve(count);
		for (size_t i = 0; i < count; ++i)
		{
			Glyph g;
			g.Width = b[widths + i];
			g.Y = b[heights + i * 2];
			g.Height = b[heights + i * 2 + 1];
			const size_t start = data + U16(b, offsets + i * 2);
			const size_t stride = indexed8 ? g.Width : (g.Width + 1) / 2;
			if (g.Width > maxWidth || g.Y + g.Height > height ||
				!Span(b.size(), start, stride * g.Height))
				return false;
			g.Pixels.resize(size_t(g.Width) * g.Height);
			for (int y = 0; y < g.Height; ++y)
				for (int x = 0; x < g.Width; ++x)
				{
					const auto value = b[start + y * stride + (indexed8 ? x : x / 2)];
					g.Pixels[y * g.Width + x] = indexed8 ? value :
						static_cast<uint8_t>((value >> ((x & 1) * 4)) & 15);
				}
			f.Map[CP1252(static_cast<unsigned int>(i))] = static_cast<int>(i);
			f.Glyphs.push_back(std::move(g));
		}
		return true;
	}

	// RA2/YR Unicode fonT and the contiguous-range RA2 editor FoNt variant.
	// The one-based Unicode map may share glyphs; decode each record once.
	inline bool DecodeBitFont(const std::vector<uint8_t>& b, Font& f)
	{
		if (b.size() < 28)
			return false;
		const bool unicode = std::memcmp(b.data(), "fonT", 4) == 0;
		const bool range = std::memcmp(b.data(), "FoNt", 4) == 0;
		if (!unicode && !range)
			return false;
		const uint32_t stride = U32(b, 8), lines = U32(b, 12);
		const uint32_t height = U32(b, 16), record = U32(b, 24);
		if (!stride || stride > 32 || !lines || lines > 255 ||
			!height || height > 255 || record != 1 + stride * lines)
			return false;
		size_t start = 0;
		uint32_t count = 0;
		if (unicode)
		{
			start = 28 + 65536 * 2;
			count = U32(b, 20);
			if (!Span(b.size(), 28, 65536 * 2) || !count || count > 65535)
				return false;
			for (size_t i = 0; i < 65536; ++i)
			{
				const auto index = U16(b, 28 + i * 2);
				if (index > count)
					return false;
				f.Map[i] = int(index) - 1;
			}
		}
		else
		{
			if (b.size() < 48 || U32(b, 20) != 1 || U32(b, 28) != 36 ||
				U32(b, 32) != 48 || U32(b, 36) != 0)
				return false;
			const auto first = U32(b, 40), last = U32(b, 44);
			if (first > last || last > 65535)
				return false;
			count = last - first + 1;
			start = 48;
			for (uint32_t i = 0; i < count; ++i)
				f.Map[first + i] = int(i);
		}
		if (!Span(b.size(), start, size_t(count) * record))
			return false;
		// Bound the expanded bitmap memory even for a highly packed file.
		if (uint64_t(count) * stride * 8 * lines > 32u * 1024u * 1024u)
			return false;
		f.Height = static_cast<int>((std::max)(lines, height));
		f.LineHeight = f.Height;
		f.Glyphs.reserve(count);
		for (uint32_t i = 0; i < count; ++i)
		{
			const size_t pos = start + size_t(i) * record;
			Glyph g;
			g.Width = b[pos];
			g.Height = int(lines);
			if (uint32_t(g.Width) > stride * 8)
				return false;
			g.Pixels.resize(size_t(g.Width) * lines);
			for (int y = 0; y < g.Height; ++y)
				for (int x = 0; x < g.Width; ++x)
					g.Pixels[y * g.Width + x] =
						(b[pos + 1 + y * stride + x / 8] & (0x80 >> (x % 8))) ? 1 : 0;
			f.Glyphs.push_back(std::move(g));
		}
		// The historical GAME.FNT also uses CP1252 in its low control range.
		// Prefer actual Unicode mappings when present.
		for (unsigned int i = 0x80; i < 0xA0; ++i)
		{
			const auto cp = CP1252(i);
			if (f.Map[cp] < 0)
				f.Map[cp] = f.Map[i];
		}
		return true;
	}

	inline bool Decode(const std::vector<uint8_t>& b, Font& f)
	{
		Font result;
		const bool bit = b.size() >= 4 &&
			(!std::memcmp(b.data(), "fonT", 4) || !std::memcmp(b.data(), "FoNt", 4));
		if (!(bit ? DecodeBitFont(b, result) : DecodeWWFont(b, result)))
			return false;
		f = std::move(result);
		return true;
	}

	inline int Measure(const Font& f, const std::wstring& s)
	{
		int w = 0;
		for (wchar_t c : s)
			w += f.Advance(static_cast<uint32_t>(c));
		return s.empty() ? 0 : w - f.Spacing;
	}

	inline std::vector<std::wstring> Wrap(const Font& f, const wchar_t* text, int maxWidth)
	{
		std::vector<std::wstring> lines;
		std::wstring remaining(text);
		while (!remaining.empty() && lines.size() < 64)
		{
			const auto first = remaining.find_first_not_of(L" \t\r\n");
			if (first == std::wstring::npos)
				break;
			remaining.erase(0, first);
			const auto newline = remaining.find_first_of(L"\r\n");
			const size_t end = newline == std::wstring::npos ? remaining.size() : newline;
			size_t fit = 0, wordBreak = 0;
			int width = 0;
			for (size_t i = 0; i < end; ++i)
			{
				width += f.Advance(static_cast<uint32_t>(remaining[i]));
				if (width - f.Spacing > maxWidth)
					break;
				fit = i + 1;
				if (remaining[i] == L' ' || remaining[i] == L'-')
					wordBreak = fit;
			}
			// Keep overwide glyphs rather than silently deleting characters;
			// the actual drawing routine clips to the cameo.
			const size_t take = !fit ? 1 : (fit < end && wordBreak ? wordBreak : fit);
			auto line = remaining.substr(0, take);
			const auto last = line.find_last_not_of(L" \t");
			if (last != std::wstring::npos)
				lines.push_back(line.substr(0, last + 1));
			remaining.erase(0, take);
		}
		return lines;
	}
}
