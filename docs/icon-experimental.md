# Rules-level Icon (Iteration XI)

On any TechnoType or SuperWeaponType, in rulesmd.ini:

    [E1]
    Icon=RIFLICON.SHP

    [IronCurtainSpecial]
    Icon=iron.png

Icon defines the production/sidebar button artwork only. It does not redefine the battlefield Image, portrait, selection representation or other graphical resources. A successful Icon takes precedence over legacy art Cameo, AltCameo, PCX cameo, SidebarImage and SidebarPCX. An omitted, empty, none, invalid, missing or unsupported Icon falls back to the existing path. No global Icon default is added. Bare names resolve as .shp. Explicit .shp, .pcx, .png, .jpg, .jpeg and .bmp are accepted. Artwork must be 60x48, as before; SHP uses frame 0 and native cameo palette (existing custom SidebarPalette on SWs where available). No scaling. No new AltIcon tag; a valid explicit Icon currently supersedes legacy veteran art as well. The optional Phobos superweapon sidebar and normal production strip both use the override. Existing cameo font/overlay tags are retained; this change does not extend the compositor to superweapons or rename its configuration. Native clocks and status decorations are preserved. Existing art definitions need not be changed. The native draw hook and Ares interaction require in-game testing. Start a fresh game because serialized extension fields changed.

Iteration XII renames the TechnoType inscription settings to IconFont and IconTextOffset without compatibility aliases. Overlay grammar and SW inscription support are unchanged.
