# Aociety Asset Library

Use the following Content Browser roots as one curated library. Do not move or
rename the third-party roots outside Unreal; move reviewed assets in-editor so
references and materials remain intact.

| Root | Purpose | Intake rule |
| --- | --- | --- |
| `/Game/Aociety` | Authored gameplay, characters, maps, UI, and final placed assets | Project-owned assets only |
| `/Game/Modular_Rural_Cabin` | Existing high-detail cabin and town environment pack | Reuse in the forest-town scene |
| `/Game/TripoModels` | Tripo Bridge import staging root | Review each import, then move approved assets to `/Game/Aociety/AssetLibrary/Tripo/<Category>` |

## Tripo intake

This optional workflow requires a separately licensed editor plugin. The local
Grove Town integration opens pre-imported assets without the Tripo bridge.

1. Open the Aociety project in UE 5.8 and verify **Edit > Plugins > Tripo
   Bridge** is enabled.
2. In Tripo Studio, use the UE Bridge export action while the UE editor is
   open. The plugin receives the FBX and PBR texture set over its local bridge.
3. The model appears below `/Game/TripoModels/<ModelName>` with organised mesh,
   material, and texture subfolders. Inspect scale, collision, normals, and
   material roughness before use.
4. In the Content Browser, move accepted assets into one of:
   - `/Game/Aociety/AssetLibrary/Tripo/Props`
   - `/Game/Aociety/AssetLibrary/Tripo/Furniture`
   - `/Game/Aociety/AssetLibrary/Tripo/Architecture`
   - `/Game/Aociety/AssetLibrary/Tripo/Vegetation`
   - `/Game/Aociety/AssetLibrary/Tripo/Characters`
5. Use **Fix Up Redirectors in Folder** after a reviewed move. Do not place
   unreviewed imports directly in the production map.

The Bridge has a fixed compiled intake root of `/Game/TripoModels`; this is
intentional so its UE 5.8 precompiled binary remains compatible. The library
workflow above keeps it separate from approved Aociety assets without patching
the vendor binary.
