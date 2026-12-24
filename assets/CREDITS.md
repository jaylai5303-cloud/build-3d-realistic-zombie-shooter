# Asset credits and licences

Checkpoint 14 ships only local assets. Every external file is either **CC0 1.0 Universal** (public-domain dedication) or **SIL Open Font License 1.1**. The exact source URL, author, byte size, size budget and SHA-256 for each pinned file live in [`assets/manifest.json`](manifest.json). `tools/import_assets.py` refuses a download whose hash or size does not match that lockfile.

Attribution is not required for CC0 files, but every creator is credited here. OFL fonts remain under the OFL; the project does not sell the fonts on their own.

## 3D character and animation

| Asset | Creator | Licence | Source |
| --- | --- | --- | --- |
| Male City Zombie rig: `InfectedCityMan.fbx`, 9 animation FBX clips and 6 body/outfit PBR textures | Rikindle3D | CC0-1.0 | [OpenGameArt: Male City Zombie, Ready for use in Game Engines](https://opengameart.org/content/male-city-zombie-ready-for-use-in-game-engines) |

The importer merges the base rig and clips into `assets/models/zombie_walker.glb`. Clip tracks are named `idle`, `idle_alt`, `walk`, `run`, `attack`, `attack_alt`, `hit`, `death` and `scream`. Texture files stay embedded in the GLB. This is an asset conversion of an unchanged rig; no new animation was authored for it.

## PBR surface textures

All maps are 1K JPEG, downloaded from Poly Haven and converted only by copying. Normal maps use the OpenGL (+Y) convention required by the shader pipeline.

| Material | Maps | Creator | Licence | Source |
| --- | --- | --- | --- | --- |
| Asphalt 02 | diffuse, normal, roughness, ambient occlusion | Rob Tuytel | CC0-1.0 | [polyhaven.com/a/asphalt_02](https://polyhaven.com/a/asphalt_02) |
| Concrete Floor Worn 001 | diffuse, normal, roughness, ambient occlusion | Dimitrios Savva (photography), Rico Cilliers (processing) | CC0-1.0 | [polyhaven.com/a/concrete_floor_worn_001](https://polyhaven.com/a/concrete_floor_worn_001) |
| Metal Plate | diffuse, normal, roughness, ambient occlusion | Rob Tuytel | CC0-1.0 | [polyhaven.com/a/metal_plate](https://polyhaven.com/a/metal_plate) |

## Audio

| Asset | Creator | Licence | Source |
| --- | --- | --- | --- |
| Zombies Sound Pack, 24 WAV vocal takes | artisticdude | CC0-1.0 | [OpenGameArt: Zombies Sound Pack](https://opengameart.org/content/zombies-sound-pack) |
| Gunshots, `22 Pistol.wav` and `22 Magnum.wav` | kurt | CC0-1.0 | [OpenGameArt: Gunshots](https://opengameart.org/content/gunshots) |
| Rain (loopable), four OGG loops | Ylmir | CC0-1.0 | [OpenGameArt: Rain (loopable)](https://opengameart.org/content/rain-loopable) |

The pistol and magnum recordings are layered and pitch-shifted at runtime for the pistol and shotgun. Rain loops are crossfaded for indoor/outdoor transitions. The heartbeat, shell casings, impacts and UI clicks are synthesised by the engine and use no external recording.

## Fonts

Both font families are distributed under the [SIL Open Font License 1.1](https://openfontlicense.org/open-font-license-official-text/). The reserved font names belong to their authors; the project uses the fonts only as rendered text.

| File | Family | Creator | Licence | Source |
| --- | --- | --- | --- | --- |
| `BarlowCondensed-SemiBold.ttf`, `BarlowCondensed-Bold.ttf` | Barlow Condensed | Jeremy Tribby | OFL-1.1 | [Google Fonts: Barlow Condensed](https://fonts.google.com/specimen/Barlow+Condensed) |
| `Inter-Variable.ttf` | Inter | Rasmus Andersson | OFL-1.1 | [Google Fonts: Inter](https://fonts.google.com/specimen/Inter) |

## Project-authored geometry

These assets were created for the Checkpoint 14 project.

| Asset | Recipe | Licence |
| --- | --- | --- |
| `shotgun_viewmodel.glb` | `shotgun_viewmodel_v1` in `tools/import_assets.py` | CC0-1.0 |
| `fuel_pump.glb` | `fuel_pump_v1` in `tools/import_assets.py` | CC0-1.0 |

These two props are generated deterministically in Blender from primitives and procedural materials. They contain no third-party meshes, scans or textures.

## Licence summaries

- **CC0-1.0** — [creativecommons.org/publicdomain/zero/1.0](https://creativecommons.org/publicdomain/zero/1.0/): the creator waives copyright and related rights to the extent allowed by law. Redistribution, modification and commercial use are permitted without attribution.
- **OFL-1.1** — [openfontlicense.org](https://openfontlicense.org/open-font-license-official-text/): fonts may be used, studied, modified and redistributed freely, including bundled with software. Modified font files must not use the reserved font name, and the font cannot be sold by itself.

If a source page changes its licence terms, replace the entry rather than weakening the lockfile. Any new asset must be CC0, OFL or another licence compatible with redistribution in source and WebAssembly builds.
