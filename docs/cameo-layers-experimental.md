# Iteration X: shared cameo layer grammar

Rules INI, [AudioVisual] and individual TechnoType sections. Local attributes override corresponding global attributes. No configuration means no new drawing operations.

    [AudioVisual]
    Cameo.Row0=2,57
    Cameo.Row1=1,58
    Cameo.Row46=1,58
    Cameo.Row47=2,57
    CameoOverlay1.Color=0,0,0
    CameoOverlay1.Row40.Opacity=10%
    CameoOverlay1.Row41.Opacity=20%
    CameoOverlay1.Row42.Opacity=30%
    CameoOverlay1.Row43.Opacity=40%
    CameoOverlay1.Row44.Opacity=50%
    CameoOverlay1.Row45.Opacity=60%
    CameoOverlay1.Row46.Opacity=70%
    CameoOverlay1.Row47.Opacity=80%
    IconFont=EDITFNT.FNT
    IconTextOffset=0,38

Both Cameo and CameoOverlayN accept .Color (RGB or none), .Opacity, .RowX, .ColumnY, .RowX.Opacity, .ColumnY.Opacity. Overlays additionally accept .Image and .Offset. Overlay indices 0-255 are sparse and drawn in ascending order. Coordinates are zero-based and inclusive; absent intervals allow the entire axis; reversed intervals clip the whole line. Opacity accepts percentages or fractions 0-1; intersections multiply the overall, row and column coefficients.

An imageless overlay has a 60x48 transparent canvas and requires Color to tint it. With explicit row opacity, unmentioned rows are transparent; with explicit column opacity, unmentioned columns are transparent. Without axis opacity, overall Opacity must be set to make an imageless colour visible. An image overlay defaults to full native opacity; transparent pixels expose Color if specified, otherwise the preceding layer. Color alone on the base cameo fills behind the native artwork. Image coordinates are local to the image before Offset; overlays are clipped to the cameo rectangle. Base opacity is applied to the entire custom composition relative to a captured pre-artwork sidebar background.

Supported overlay images: PNG, JPG/JPEG, BMP through WIC, PCX through the native loader (opaque RGB). SHP overlay image decoding is not included in this first pass; native SHP base artwork continues through the original engine renderer. No scaling, geometry changes or new hitboxes. Native production clocks, queue counters and other vanilla status graphics drawn after the inscription hook are outside the custom layer composition. Existing separate superweapon sidebar not addressed.

Background snapshot correctness during incremental redraws and Ares PCX replacement hook interactions require in-game testing. The new configuration is serialized; use a fresh game. This is experimental.

## Iteration 17: Icon overlays and veterancy

`IconOverlayN` and `Icon` are the preferred layer prefixes; `CameoOverlayN` and `Cameo` remain aliases. Existing per-property rules still apply. Example:

```ini
[AudioVisual]
IconOverlay1.Offset=2,2
VeterancyLevel=2
IconOverlay1.Image=veteran.shp
VeterancyLevel=3
IconOverlay1.Image=elite.shp
IconOverlay2.Image=star.png

[E1]
Icon=RIFLICON
VeterancyLevel=2 / IconOverlay1.Offset=4,3
```

Resolve all ranks from 1 to the production rank in ascending order, applying global attributes before local attributes at each rank; only explicitly set properties override inherited values. `Image=none` clears the inherited image (an inherited color may still draw). The sidebar currently resolves only ranks 1 and 2. Level 3+ is stored for future production-rank support. This applies to TechnoTypes in the normal production strip, not superweapons.

SHP frame 0, including bare filenames, is accepted for overlays using the native cameo palette. It is rendered to an isolated memory surface and converted to RGBA so it follows the same offset, clip and opacity path as other image formats. The icon canvas stays 60x48; overlay dimensions may differ. This is experimental and requires build and in-game testing. New serialized level fields require a fresh game. General predicate syntax is not introduced.
