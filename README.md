# Dating Sim Engine

Mod-first simulation platform. Game content and dating mechanics are data-defined packages. C++20 gameplay and mod-library core, SQLite index, native-host Godot desktop prototype, Python reference/authoring tools.

Default registry: https://github.com/dusparr/dating-sim-github-locations

Development policy: no runners (hosted or self-hosted), Actions workflows, artifacts, binary releases or paid infrastructure until explicitly authorized. Local tests only; report actual results.

Security: no executable mod scripts, native plugins, raw filesystem/network access, or engine resource loading from mods. Validate archives and metadata before activation; isolate decoding and enforce budgets. No guarantee against parser vulnerabilities.


## Quick start on Windows

Clone or download this repository, install CMake 3.20+, Visual Studio C++
build tools, Godot 4 and local development packages for OpenSSL, SQLite3,
libcurl and zlib. No Python is required to build and play; Python is required
for the authoring wizard and extended validation.

Double-click **BuildAndRun.bat** in the repository root, or run it from a
Developer Command Prompt:

```bat
BuildAndRun.bat
BuildAndRun.bat -Godot "C:\Godot\Godot.exe"
BuildAndRun.bat -NoLaunch
BuildAndRun.bat -Config Debug -Validate -Godot "C:\Godot\Godot.exe"
```

The launcher always configures and incrementally builds the local sources
(default Release), then opens the Godot project with the native manager and
decoder. For a preinstalled vcpkg toolchain, set `VCPKG_ROOT` or pass
`-ToolchainFile "C:\vcpkg\scripts\buildsystems\vcpkg.cmake"`.
The launcher uses classic local packages without installing dependencies
automatically. If you already use vcpkg and need the x64 development packages,
install them explicitly in your local toolchain:

```bat
C:\vcpkg\vcpkg.exe install openssl sqlite3 curl zlib --triplet x64-windows
set VCPKG_ROOT=C:\vcpkg
BuildAndRun.bat -Godot "C:\Godot\Godot.exe"
```

Set `GODOT_EXE` to a full Godot executable path if not on PATH;
set `DATING_NO_PAUSE=1` to suppress the batch failure pause in scripts.
The Windows launcher invokes only the trusted repository PowerShell script
with a process-local execution policy override; it does not change system
policy.

For manual CMake builds:

```bat
cmake -S . -B build
cmake --build build --config Release --target dating_player
```

The `dating_player` target builds both `dating_manager.exe` and
`dating_decode.exe`; the frontend uses these trusted sibling executables.
See [native build instructions](docs/native-port.md) for dependency setup.

## Native C++20 gameplay candidate

The native core reads existing compiled packs, resolves dependencies, runs bounded Safe Script, validates typed life content, and executes the reference dating game, including dialogue loops, directed relationships, inventory, events, interruptions, appointments, minigames, version-2 save/replay and staged approved vault data. A Windows handle-relative vault backend is implemented; Windows compilation and runtime security checks still need to be executed. The native local mod manager now supports SQLite indexing, mod installation, streamed author-directory packing, profile compilation/reuse and transactional activation. Managed save slots retain their original compiled-profile identity, including after switching mods. See [native mod library](docs/native-manager.md). The native host also supports pinned GitHub download plans, named loadouts and cache maintenance. The Godot desktop prototype provides a graphical mod library and visual novel screen. Nexus/LoversLab use browser-authorized import. See [frontend and debugging guide](docs/native-frontend.md). See [native migration and local build instructions](docs/native-port.md).

- Windows 10/11 is the primary target for new native host features. On Windows, run `.\tools\launch_windows.ps1 -Godot "C:\Godot\Godot.exe"` from Developer PowerShell (locally installed build dependencies required); add `-Validate` for regression tests. The separate `.\tools\native_check.ps1` runs full local checks. Use CMake, MSVC, OpenSSL Crypto, SQLite3, libcurl, zlib and Python installed. See the build guide for dependencies and options.
- On Linux, run `python -m tools.native_check` to build and test locally (C++20, SQLite3, libcurl, zlib and OpenSSL development libraries required).
- Run `python -m tools.native_check --sanitize` on Linux to repeat the checks with undefined-behavior sanitizer.

## Playable alpha and mod authoring

Install the expanded demo on the opening screen: four independent original
data-only modules (town, people, social, guest). The guest character Mira is
scheduled in SCHOOL and CAFE locations supplied by another mod, has a looping
archive conversation, and unlocks a scheduled date through shared affinity.
The same four modules can be discovered from the test registry
`dusparr/dating-sim-repo-test`. See [alpha testing and authoring](docs/alpha.md).

## Local prototype

- Run `python -m tools.life_demo` for a complete reference-game date and local package activation.
- Run `python -m tools.life_ui` (Python with Tkinter) to play Harbor Days and manage local mods. Optional trusted PNG decoding is disabled by default.
- Run `PYTHONDONTWRITEBYTECODE=1 python -m unittest discover -s tests -v` for local regression tests.

Authoring: [scripting](docs/scripting/README.md), [Python-shaped Safe Script](docs/scripting/script.md), [life content](docs/scripting/life.md), [game capability API](docs/scripting/life_api.md), [LLM guide](docs/scripting/LLM_AUTHORING.md). Mods can use bounded functions, loops, collections and conditional dialogue without access to executable Python or OS APIs. Native headless gameplay and the initial Godot host bridge are implemented; persistent native sessions, explicit vault controls and separate bounded PNG/WAV decoding are implemented; full OS sandboxing and Windows validation remain pending. GitHub downloads use reviewed pinned plans; Nexus and LoversLab require browser-authorized manual import.

Run `python -m tools.life_demo --minigame` for the packed minigame and gift-transfer demonstration. The reference game now also supports a turn-based ring-toss minigame, inventory rewards, gifts, typed scripting APIs and pure dependency-checked cross-mod function exports.

All enabled mods share validated game-state write permissions. Optional [player-approved mod data storage](docs/scripting/mod_storage.md) allows a bounded engine-managed JSON vault, never raw filesystem access. Both the Python reference and Godot native frontend expose explicit grant and flush controls. Grants apply only to the next native session and are not persisted.


## Content creation and journal tools

- `python -m tools.mod_wizard --gui` opens a standalone trusted Tkinter wizard
  for creating original characters, locations, tag-selected schedules,
  conversations, activities, a quest and a read-only panel. Select a new
  output directory. Defaults target Harbor Days; change world, dependency and
  route anchor for another base mod. Use `--help` for noninteractive CLI usage.
  Validate with `tools.mod_check` and import via **Pack source folder**.
- In the native game: recent conversation history, persistent quest
  objectives, declarative mod panels and read-only developer diagnostics.
- Review/copy non-vault v2 saves to an updated active profile from the library.
- Run `python -m tools.native_authoring_check --engine build/Debug/dating_manager.exe`
  for focused local feature checks, or the normal native suite for regressions.


## Systems demo, graph editor and campaigns

- **Install systems demo** from the opening library: an optional fifth
  original content pack exercises interactive panel inputs, seeded NPC
  relationships and tag-driven dynamic encounters.
- `python -m tools.conversation_editor [life.json]` opens the local visual
  dialogue graph editor (Python/Tkinter). Add nodes, choices, loops, state
  requirements, effects and conditional branches; save to a new JSON file.
  Validate the whole mod with tools.mod_check before import.
- Named campaigns provide quicksave, three rotating autosaves, filtered
  save lists and rollback with a preserved backup. See the
  [frontend guide](docs/native-frontend.md).
- Run `python -m tools.native_systems_check --engine build/Debug/dating_manager.exe`
  for the local systems/graph acceptance checks.
