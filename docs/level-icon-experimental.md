# Veterancy-qualified production icons (Iteration 15)

Both forms are equivalent in rulesmd.ini:

    [E1]
    Icon = CONSICON
    VeterancyLevel = 2 / Icon = CONSVET
    VeterancyLevel = 3 / Icon = CONSELT

    [E1]
    VeterancyLevel = 1
    Icon = CONSICON
    VeterancyLevel = 2
    Icon = CONSVET
    VeterancyLevel = 3
    Icon = CONSELT

The implicit level is 1. An explicit VeterancyLevel = 1 returns to the ordinary definition. Level 1 properties normalize to unqualified keys; higher levels normalize to VeterancyLevel2/Icon, etc. Standalone qualifiers open a section-local scope; one-line qualifiers do not change it. Spaces and tabs around delimiters are insignificant. Positive decimal ranks up to INT_MAX are supported. Zero is not a scope terminator. The experimental Lv spelling is retired without an alias.

This iteration interprets only scoped Icon at levels above 1. Other higher-level properties are kept separate from ordinary properties but are not interpreted. No general attribute inheritance, alternate production entry points, level-dependent buildability, or promotion changes have been implemented.

Current sidebar selection uses level 1 for ordinary production and level 2 for the existing country/infiltration veteran-production predicate. A valid level 2 icon takes precedence over the ordinary Icon, followed by legacy artwork if neither loads. Level 3 and above are stored but cannot yet be selected by the existing production-rank resolver. Academy and independent spawn-veterancy mechanisms are not included. Native AltCameo remains a fallback. Icon resource formats are unchanged.

Iteration 15 relocates the new-section reset hook to 0x525DC1, a complete five-byte CMP instruction in the supplied gamemd.exe. The Ares.dll .syhks00 table contains a seven-byte hook at 0x525E44, which overlapped the previous hook at 0x525E47. The four revised hook ranges do not overlap entries in that supplied Ares table. Runtime compatibility still requires testing; successful compilation alone does not establish it. Start a new skirmish for testing.
