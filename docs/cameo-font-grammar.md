# Iteration IX — cameo inscription grammar

In rulesmd.ini:

    [AudioVisual]
    CameoFont=none
    CameoTextOffset=0,38

    [Guerri]
    CameoFont=EDITFNT.FNT

    [NAPOWR]
    CameoFont=GAME.FNT

CameoFont on a TechnoType overrides the global font. Unspecified/empty local font inherits the global font. Unspecified/empty global font is treated as none. An explicit none disables lettering, including when the global font is set. Invalid or missing font resources suppress lettering. CameoTextOffset retains the existing global default (0,38) and per-type inheritance.

The experimental tags CameoText, CameoText.Font and CameoText.Offset are removed, not aliases. Update existing INI definitions accordingly. No font is activated by the former Boolean. The existing decoder, resource cache, numeric font-value aliases, wrapping and renderer are unchanged.

This changes extension serialization. Start a new game rather than loading earlier experimental saves. This document supersedes the syntax in earlier cameo-font iteration notes.
