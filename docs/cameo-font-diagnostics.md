# Cameo font diagnostics (iteration VI)

The log now records each distinct TechnoType ID, requested selector, effective offset and enable state once instead of the first 64 draws. Search for [CameoText layout v3] and [CameoText global v3].

The layout log reports the raw INI selector, actual drawing flags and the native global BitFont pointer, internal data pointer and glyph height. It logs disabled types too. Rendering behaviour is unchanged.

Static inspection of the supplied YR 1.001 executable shows that Simple_Text_Print_Wide at 0x4A5EB0 directly loads the BitFont singleton at 0x89C4D0 (instruction 0x4A5EC8). The routine tests the high-byte flags for alignment/background, not the font selector nibble. The wide formatting wrapper at 0x4A60E0 calls this routine.

The native BitFont constructor at 0x433880 accepts a filename, calls the native font resource loader at 0x433990, then initializes per-font state at 0x434700. The loader recognizes fonT and FoNt signatures. This suggests a path to multiple independent native Unicode font objects, with scoped substitution of the global pointer during cameo rendering. A resource-format validator, object ownership and lifetime handling are still needed before exposing arbitrary font filenames. No external font loader or change in activation syntax is included in this diagnostic commit.
