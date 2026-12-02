# Level-qualified production icons (Iteration XIII)

Both of these spellings are equivalent in rulesmd.ini:

    [E1]
    Icon = CONSICON
    Lv = 2 / Icon = CONSVET
    Lv = 3 / Icon = CONSELT

    [E1]
    Icon = CONSICON
    Lv = 2
    Icon = CONSVET
    Lv = 3
    Icon = CONSELT

Spaces and tabs around the qualifier and delimiters are lexically insignificant. Whitespace inside a literal value is preserved. Positive decimal levels are stored sparsely, up to INT_MAX, not limited to the three current ranks. Standalone Lv opens a scope for subsequent keys in that section; another Lv or a section header ends it; Lv = 0 explicitly returns to root scope. Qualified one-line keys do not change the open scope. Put ordinary root properties before the standalone Lv lines or use Lv = 0. The parser internally rewrites the keys as Lv2/Icon, etc., before the native first-equals split.

This iteration consumes only scoped Icon. Other scoped properties are kept separate from the root, but not interpreted. No general attribute inheritance, level-dependent font or portrait, or section syntax [E1/Lv=2] has been implemented.

Current production selection is level 1 for rookie, 2 when the existing country/infiltration-based veteran cameo predicate is true. A valid exact level icon wins, followed by the unqualified Icon, followed by the existing legacy art path. Level 3 (Elite) and higher definitions are retained, but not displayed by the current binary production rank resolver; a subsequent level system is needed to select them. No unit promotion changes the production button. Academy and other independent spawn-veterancy mechanisms are not yet modeled by the sidebar rank resolver. Native legacy AltCameo still works when no new icon loads. The renderer supports the same resource formats as Icon.

INI parser hooks cover fresh and merge paths; addresses verified in the provided gamemd.exe and no exact addresses overlap the provided Ares hook table. Runtime compatibility still requires testing. Serialized data changes; start a fresh skirmish.
