# Experimental external cameo fonts (iteration VII)

In rulesmd.ini:

    [AudioVisual]
    CameoText.Font=GAME.FNT
    CameoText.Offset=0,38

    [Guerri]
    CameoText.Font=small.fnt

    [SLAV]
    CameoText.Font=none

A font name implicitly enables text. Empty/unset unit font inherits the global font. An explicit local legacy CameoText=no suppresses inherited fonts; a local filename overrides that legacy boolean. If no font is specified anywhere, the old CameoText=yes enables GAME.FNT. none and invalid/missing resources suppress text. The old numeric 6/8/9 are compatibility aliases for the same native game font, not separate fonts.

External fonts must be YR Unicode BitFont resources (fonT/FoNt), not original TS bitmap FNT, BMFont, or TTF. The native loader is invoked after a bounded validation of the header, 1-based glyph map, record widths and bitmap extent. The native fallback glyph must be provided at U+0058. Maximum file size 8 MiB, up to 16 external resource names per process (including failures). The cache retains font allocations for the process lifetime; restart to replace assets. The scoped active pointer is restored immediately after drawing. Only sidebar inscriptions use it.

Centered white lettering uses measured glyph advances, wraps at spaces/hyphens when possible and otherwise between UTF-16 BMP units, and draws upward from the offset. Lines outside the cameo vertically are omitted. Width limit 58 pixels; alignment and max width are not yet configurable. Unicode input encoding and complex script shaping are not changed. This modifies serialized extension fields; begin a new game rather than loading an older experimental save. No runtime or compiler validation yet.

Native addresses and layouts were checked against the supplied gamemd.exe (YR 1.001); external font resources have not been tested in game.
