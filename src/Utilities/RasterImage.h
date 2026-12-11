#pragma once
#include <cstring>
#include <Surface.h>

namespace RasterImage
{
	inline bool IsPCX(const char* name)
	{
		const char* ext = name ? strrchr(name, '.') : nullptr;
		return ext && !_stricmp(ext, ".pcx");
	}

	inline bool IsSupported(const char* name)
	{
		const char* ext = name ? strrchr(name, '.') : nullptr;
		return ext && (!_stricmp(ext, ".pcx") || !_stricmp(ext, ".png")
			|| !_stricmp(ext, ".jpg") || !_stricmp(ext, ".jpeg") || !_stricmp(ext, ".bmp"));
	}

	struct View { int Width = 0, Height = 0; const unsigned char* RGBA = nullptr; };
	View Pixels(const char* name);
	bool Draw(const char* name, DSurface* surface, const RectangleStruct& dest);
	// Rules-level icon override; native SHP or raster, with legacy fallback on failure.
	bool DrawIcon(const char* name, DSurface* surface, const RectangleStruct& dest, ConvertClass* palette = nullptr);
}
