# Name fallback (experimental)

When an AbstractType's UIName label is empty, its current Name is converted to wide text and used as the UIName. Explicit CSF labels (including Ares NOSTR: syntax) are unchanged; an unresolved nonempty label is not silently converted.

Example rules:

```ini
[Guerri]
Name=Guerrillero
CameoText=yes
```

A subsequent included INI or map that changes Name can change the displayed name when UIName remains empty. An inherited nonempty UIName takes precedence. The standard engine Name field is limited to 48 bytes plus terminator; conversion uses the Windows ANSI code page. This is not a new UTF-8 INI implementation.

The fallback is intended to apply to ordinary UIName consumers, including tooltips and dynamic cameo text, and is reconstructed on the native no-init path. Map reloading and save/load require in-game verification.
