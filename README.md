# Checkpoint 14

A single-player, first-person zombie survival shooter set at a rain-soaked ferry checkpoint. Hold the gate for six waves and reach extraction. The visual target is grounded emergency-response realism: near-black blue-grey surfaces, sodium-amber work lights, a flashlight cutting through rain and fog, two-hit headshot feedback, and weighted weapons rather than arcade spraying.

## Status in this checkout

The full vertical slice from the approved plan is present:

- `src/main.cpp` and `src/game/`, `src/world/`, `src/platform/`, `src/render/`, `src/audio/`, `src/ui/` — deterministic 120 Hz rules (pistol + pump shotgun, walkers and runners, six waves), the Checkpoint 14 yard with Jolt physics and a 1 m flow field, the raylib renderer with rain/fog/bloom/ACES post-processing, pooled VFX, audio, keyboard/mouse, gamepad and touch input, and the Title, HUD, Pause, Settings and Results screens.
- `shaders/` — PBR, shadow, rain and post-processing GLSL, embedded into the binary by CMake at configure time.
- `CMakeLists.txt` — C++20 native and Emscripten build with pinned raylib 6.0, GLM 1.0.3, Jolt Physics 5.7.0 and Catch2 3.16.1. Builds `build/bin/checkpoint14` on desktop and `build-web/dist/web/index.html` under Emscripten.
- `tests/CMakeLists.txt`, `tests/test_game.cpp` and `tests/test_pipeline.py` — manifest, importer, shell and theme checks plus Catch2 tests for game rules, waves and physics.
- `tools/import_assets.py` — source-locked download, validation, Blender FBX-to-GLB importer and procedural prop builder.
- `assets/manifest.json` and `assets/CREDITS.md` — every external file pinned with author, licence, SHA-256, byte size and output budget.
- `web/shell.html` and `web/theme.css` — loading, failure, focus-pause, rotate and touch-control shell, with one token system for colours, type, spacing, radii, shadows and motion.

Textures, audio and fonts are imported under `assets/textures`, `assets/audio` and `assets/fonts`. The three GLB models (`zombie_walker.glb`, `shotgun_viewmodel.glb`, `fuel_pump.glb`) were **not** imported because Blender is not installed on this machine, so `--check-files` reports those three as missing; the renderer draws the zombie, shotgun viewmodel and fuel pump from primitive geometry instead. Re-run `python3 tools/import_assets.py --import` on a machine with Blender to produce them.

## Controls

| Input | Move | Look | Fire / Aim | Reload / Swap | Pause |
| --- | --- | --- | --- | --- | --- |
| Keyboard + mouse | `W A S D` | Mouse | LMB / RMB | `R` / `Q` or `1`–`2` | `Esc` |
| Xbox-layout gamepad | Left stick | Right stick | RT / LT | X / Y | Start |
| Touch | Left stick | Drag right side | Fire / Aim buttons | Reload / Swap buttons | Shell pause |

Touch play requires landscape. In portrait, `web/shell.html` displays a rotate prompt instead of asking the player to squeeze the controls into a narrow viewport. Keyboard/mouse play captures the pointer on the canvas; losing focus, hiding the tab or releasing pointer lock pauses through the shell overlay and emits `checkpoint14:focus-lost`.

## Build

Requirements: CMake 3.24+, a C++20 compiler, Python 3.10+ for the checks, and optionally Emscripten 4.x for the browser target and Blender 4.2+ for model import. On Debian/Ubuntu, raylib's desktop GLFW backend also needs `libasound2-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev`.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Then run the game from the project root so it can find `assets/`:

```bash
./build/bin/checkpoint14
```

The test checks run without downloading dependencies or touching the network; the first configure fetches the pinned dependency archives declared in `CMakeLists.txt`.

Browser build (requires Emscripten; not tested in this environment):

```bash
emcmake cmake -S . -B build-web -DCMAKE_BUILD_TYPE=Release -DCHECKPOINT14_BUILD_TESTS=OFF
cmake --build build-web -j
# Output: build-web/dist/web/index.html, index.js, index.wasm, index.data, theme.css
```

The Emscripten target uses `web/shell.html` as its shell and preloads `assets/` at `/assets`; `web/theme.css` is copied beside the output. The intro uses WebGL2 (`MIN_WEBGL_VERSION=2`, `MAX_WEBGL_VERSION=2`) and exports the `ccall`, `cwrap`, `UTF8ToString` and `HEAPF32` runtime helpers.

## Asset pipeline

The manifest is the single source of truth. `sha256`, `source_size_bytes`, `source_url` and `size_budget_bytes` describe the pinned input; `local_path` and `exports` describe the runtime outputs. External assets are CC0-1.0 or OFL-1.1; procedural props live under `procedural_assets`.

```bash
python3 tools/import_assets.py --validate                 # source lock, credits, budgets
python3 tools/import_assets.py --list                     # id, type, licence, output path
python3 tools/import_assets.py --download                 # verify sources into assets/.cache/sources
python3 tools/import_assets.py --import --blender blender # build outputs (textures/fonts/audio + GLBs)
python3 tools/import_assets.py --all                      # validate, download, import, check outputs
python3 tools/import_assets.py --validate --check-files   # verify materialised files and budgets
```

`--offline` refuses network access and uses only already-verified cache files; `--only ID` limits work to one entry; `--json` makes every mode machine-readable. Downloads go to a `.part` file and are renamed only after the byte size and SHA-256 match. A mismatch aborts without overwriting a good cache file.

`blender_fbx_to_glb` extracts `InfectedCityMan.fbx`, the nine animation FBXs and six PBR textures, imports each clip as an NLA track (`idle`, `idle_alt`, `walk`, `run`, `attack`, `attack_alt`, `hit`, `death`, `scream`), caps textures at 1024 px and exports one JPEG-textured GLB. If raylib 6.0 cannot load the resulting skeleton or clips, replace the entry with the Quaternius CC0 zombie rig, update `assets/CREDITS.md` and re-pin the manifest rather than weakening the check.

The importer writes `output_sha256` and `output_size_bytes` into the manifest after a successful import. `--check-files` also rejects unlisted files under `assets/models`, `assets/textures`, `assets/audio` and `assets/fonts`, so every shipped runtime file stays accounted for. In this checkout it reports the three GLBs above as missing; manifest validation (`--validate`) passes.

## Web shell and theme

`web/shell.html` is both the Emscripten shell template and a standalone failure screen. It contains one `{{{ SCRIPT }}}` placeholder inside `<template id="engine-template">`; Emscripten replaces that with its generated script tag, and the shell injects the tag only after WebGL2 and WebAssembly checks pass.

States covered:

- **Loading:** branded left-aligned boot view over the live canvas, real progress from Emscripten run dependencies, tabular percentage.
- **Unsupported WebGL2 / WebAssembly:** explicit message and `Retry`.
- **Missing, failed or timed-out engine:** distinct messages with a focusable `Retry` button and collapsible technical details.
- **Focus loss / pointer-lock release / tab hidden:** pause overlay with `Resume` and `Restart run`, plus `checkpoint14:focus-lost`, `checkpoint14:resume` and `checkpoint14:restart` DOM events.
- **Rotate prompt:** shown in portrait on coarse-pointer or narrow phone viewports.
- **Touch controls:** left stick, right-side drag-to-look, and 60–84 px Aim, Reload, Swap and Fire buttons. The engine reads state through `window.Checkpoint14Shell` (`touch`, `consumeLook()`, `consumeAction(name)`, `requestPause(reason)`, `resume()`), so no C ABI needs to be invented for the shell.
- **Pixel ratio:** device pixel ratio is capped at `2` on desktop and `1.5` on coarse pointers, then reported via `checkpoint14:resize` and the canvas backing size.
- **Accessibility:** semantic buttons with labels, `:focus-visible` rings, disabled styling, `aria-pressed` on touch buttons, 44 px minimum targets, a `role="progressbar"` with `aria-valuenow`, and a reduced-motion path that stops rain, pulse and rotate animations.

`web/theme.css` defines the whole token set in `:root`: background `#070b0f`, raised surface `#121c26`, border `#243240`, body text `#e8eef2`, muted text `#93a4b2`, sodium amber `#ffb000`, damage red `#e5484d`, focus blue `#7bd4ff`; 4/8 px spacing steps; 2 px and 4 px radii; two shadows; 120/180 ms motion. It uses local font stacks with `Barlow Condensed` and `Inter` first when the imported font files are installed or bundled, and makes no external requests.

## Performance targets

These are budgets for the implementation, not measurements taken in this environment:

- 60 fps at 1080p on desktop; 30 fps minimum at the Low preset on a mid-range phone.
- Fixed 120 Hz simulation, frame delta capped at 50 ms, render interpolation between steps.
- Under 4 ms simulation and 12 ms rendering per desktop frame.
- At most 12 live zombies from a pool of 16; 1 m flow-field grid recomputed at 4 Hz.
- Runtime asset budgets: 41.6 MiB planned against a 64 MiB total / 48 MiB web cap.

## Layout

```text
CMakeLists.txt             native + Emscripten build, shader embedding, pinned dependencies
shaders/                   PBR, shadow, rain and post-processing GLSL
src/main.cpp               window, fixed-step loop, asset check, web frame hooks
src/game/                  rules: player, weapons, zombies, waves, types
src/world/                 Checkpoint 14 yard layout, spawns, lights, flow field
src/platform/              Jolt physics, input, settings, touch bridge
src/render/                raylib renderer, post-processing and pooled VFX
src/audio/                 raylib audio playback and synthesized cues
src/ui/                    theme tokens, screens and HUD
tools/import_assets.py     manifest validator, downloader, Blender importer
assets/manifest.json       source lock and runtime budget
assets/CREDITS.md          authors, licences and modification notes
web/shell.html             Emscripten shell, loading/failure/pause/touch UI
web/theme.css              shared design tokens and shell styling
tests/CMakeLists.txt       CTest registration (Python checks + Catch2 when tests/*.cpp exist)
tests/test_game.cpp        Catch2 tests for rules, waves and physics
tests/test_pipeline.py     manifest, importer, shell and theme checks
```

## Licences

Project code is part of this repository. External assets are CC0-1.0 (zombie rig and animation, Poly Haven textures, OpenGameArt audio, procedural props) or SIL OFL 1.1 (Barlow Condensed, Inter). Full credits and licence summaries are in [`assets/CREDITS.md`](assets/CREDITS.md); individual hashes and source URLs are in [`assets/manifest.json`](assets/manifest.json).
