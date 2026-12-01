# Unified cameo bitmap fonts (Iteration VIII)

The existing CameoText.Font syntax now accepts original TS WWFont v4 files directly, alongside RA2/YR fonT and single-range FoNt. No format conversion, MIX repacking or temporary modification of the native BitFont singleton is needed. CCFileClass reads the resource. Both decoders produce common glyph objects with Unicode addressing, pixel indices, glyph widths and Y offsets.

    [AudioVisual]
    CameoText.Font=EDITFNT.FNT
    CameoText.Offset=0,38

    [Guerri]
    CameoText.Font=GRAD6FNT.FNT

    [SLAV]
    CameoText.Font=none

TS glyph byte indices are retained; current full-shadow composition maps 0 to transparent, 2/3 to black and all other nonzero indices to white. This matches the general approach of TS full-shadow palette assignment, not its exact color schemes or gradient palettes. TS legacy character indices map as CP1252. YR Unicode maps may share bitmap records. YR uses a generated black outline. The old GAME.FNT aliases still select the named resource. Rendering uses common measured widths, one pixel spacing, 58-pixel wrapping, upward lines and hard clipping to the 60x48 cameo. For tall fonts, the final line is moved upward to fit. Line spacing and exact original TS font-specific metrics are not yet reproduced.

Files are bounded and table offsets checked before reading. Cached decoded fonts are limited to 16 resource names. The common renderer is only used for cameo lettering. BitmapFont.h is independent of the game renderer to allow portable decoder testing. Atlas/SHP support, custom palettes and UTF-8 INI parsing remain out of scope.

Format references:
- https://moddingwiki.shikadi.net/wiki/Westwood_Font_Format_v4
- https://moddingwiki.shikadi.net/wiki/Westwood_Unicode_BitFont_Format
- https://moddingwiki.shikadi.net/wiki/Westwood_BitFont_Format
- https://github.com/Phobos-developers/ra2fnt (MSB-first glyph bitmap storage)
- https://github.com/OpenTS-Developers/TibSun/blob/dbfbfbfaac40364ce7e1cd8fad7bcade5c6fb0d4/code/dialog.cpp (full-shadow palette assignment)
