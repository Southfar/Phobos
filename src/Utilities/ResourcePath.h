#pragma once

#include <string>
#include <string_view>
#include <utility>

// Pure resource nomination; native file access and ownership are separate.
namespace ResourcePath
{
	enum class Format { Invalid, SHP, VXL, HVA };

	inline char Fold(char c)
	{
		return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
	}

	inline bool Equal(std::string_view a, std::string_view b)
	{
		if (a.size() != b.size()) return false;
		for (size_t i = 0; i < a.size(); ++i)
			if (Fold(a[i]) != Fold(b[i])) return false;
		return true;
	}

	inline Format Classify(std::string_view path)
	{
		const auto slash = path.find_last_of("/\\:");
		const auto begin = slash == std::string_view::npos ? 0 : slash + 1;
		const auto dot = path.find_last_of('.');
		if (dot == std::string_view::npos || dot <= begin) return Format::Invalid;
		const auto ext = path.substr(dot);
		if (Equal(ext, ".shp")) return Format::SHP;
		if (Equal(ext, ".vxl")) return Format::VXL;
		if (Equal(ext, ".hva")) return Format::HVA;
		return Format::Invalid;
	}

	inline bool IsQualified(std::string_view path)
	{
		return path.find_first_of("/\\:") != std::string_view::npos;
	}

	inline std::string Normalize(std::string_view path)
	{
		std::string result(path);
		for (auto& c : result) if (c == '/') c = '\\';
		return result;
	}

	struct Nomination
	{
		Format ImageFormat = Format::Invalid;
		std::string Image;
		std::string HVA;
	};

	// Missing explicit HVA retains the same-stem convention, including its
	// directory. Explicit bare HVA names are independent, not relative to VXL.
	// A SHP has no HVA, even if that key is present.
	inline bool Resolve(std::string_view image, std::string_view hva, Nomination& out)
	{
		Nomination candidate;
		candidate.ImageFormat = Classify(image);
		if (candidate.ImageFormat != Format::SHP && candidate.ImageFormat != Format::VXL)
			return false;
		candidate.Image = Normalize(image);
		if (candidate.ImageFormat == Format::VXL)
		{
			if (hva.empty())
				candidate.HVA = candidate.Image.substr(0, candidate.Image.size() - 4) + ".hva";
			else
			{
				if (Classify(hva) != Format::HVA) return false;
				candidate.HVA = Normalize(hva);
			}
		}
		out = std::move(candidate);
		return true;
	}
}
