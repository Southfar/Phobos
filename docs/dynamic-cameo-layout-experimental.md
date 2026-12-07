# Dynamic cameo lettering: experimental layout controls

In [AudioVisual] or in an individual TechnoType section:

- CameoText=yes/no enables the feature (global default no).
- CameoText.Offset=0,38 sets a pixel offset from the horizontal centre and top edge of the 60x48 cameo. Positive X moves right; positive Y moves down. The default reproduces the working iteration II.
- CameoText.Font=8 selects the existing Point8 native renderer (default). 6 selects Point6Grad experimentally. Other integers fall back to Point8. These are native font selectors, not arbitrary scaling factors; verify the visual result in game.

Example:

```ini
[AudioVisual]
CameoText=yes
CameoText.Offset=0,34
CameoText.Font=6

[Guerri]
CameoText.Offset=0,38
CameoText.Font=8
```

Unit-specific unset options inherit the global values. The full sidebar clipping rectangle remains unchanged. Text is centred, single-pass, and not automatically wrapped or fitted. New serialized fields can invalidate older savegames. Test from a fresh skirmish.
