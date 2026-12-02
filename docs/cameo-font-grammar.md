# Iteration IX — cameo inscription grammar

In rulesmd.ini:

    [AudioVisual]
    IconFont=none
    IconTextOffset=0,38

    [Guerri]
    IconFont=EDITFNT.FNT

    [NAPOWR]
    IconFont=GAME.FNT

IconFont on a TechnoType overrides the global font. Unspecified/empty local font inherits the global font. Unspecified/empty global font is treated as none. An explicit none disables lettering, including when the global font is set. Invalid or missing font resources suppress lettering. IconTextOffset retains the existing global default (0,38) and per-type inheritance.

The experimental tags CameoText, CameoText.Font and CameoText.Offset are removed, not aliases. Update existing INI definitions accordingly. No font is activated by the former Boolean. The existing decoder, resource cache, numeric font-value aliases, wrapping and renderer are unchanged.

This changes extension serialization. Start a new game rather than loading earlier experimental saves. This document supersedes the syntax in earlier cameo-font iteration notes.

Iteration XII: IconFont and IconTextOffset replace CameoFont and CameoTextOffset outright; the old spellings are not recognized. Serialization order, default offset and rendering behavior are unchanged. The renderer remains TechnoType-only. Offset X is relative to the horizontal center, positive right; offset Y is relative to the top of the 60x48 icon, positive down, and places the final line subject to a bottom clamp (48 minus font height). Earlier lines stack upward.
