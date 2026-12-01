# Experimental raster cameos

In artmd.ini, a normal TechnoType art section can use an explicit .png, .jpg, .jpeg, .bmp or .pcx extension in Cameo and AltCameo.

```ini
[GUERRI]
Cameo=guerrillero.png
AltCameo=guerrillero-vet.png
```

Use 60x48 images. Extensionless and SHP entries retain the native engine path; legacy CameoPCX/AltCameoPCX remain untouched. Avoid combining the new raster entries and legacy PCX overrides on the same type during initial testing. MissingCameo also recognizes the new formats. PNG alpha is blended onto the native 16-bit surface; PCX uses its existing color key. Decoded data is cached for the process, so restart after replacing image files. Files are retrieved through CCFileClass; loose and MIX retrieval need runtime verification. No scaling or other UI consumers are implemented yet. WIC reads the first frame, with compressed input limited to 16 MiB and dimensions to 2048x2048. Alternate cameos and interaction with Ares require runtime verification.

CameoText.Font=9 selects the YR Efnt enum (the TS cameo font selector). The actual YR font and glyph size remain unverified. Values 6 and 8 retain their earlier behaviour. Word wrapping is not yet implemented. New serialized fields require a new skirmish for testing.
