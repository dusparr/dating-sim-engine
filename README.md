# Dating Sim Engine

Mod-first simulation platform. Game content and dating mechanics are data-defined packages. C++20 native foundation, current Python gameplay/interpreter prototype, SQLite index, planned Godot production presentation.

Default registry: https://github.com/dusparr/dating-sim-github-locations

Development policy: no runners (hosted or self-hosted), Actions workflows, artifacts, binary releases or paid infrastructure until explicitly authorized. Local tests only; report actual results.

Security: no executable mod scripts, native plugins, raw filesystem/network access, or engine resource loading from mods. Validate archives and metadata before activation; isolate decoding and enforce budgets. No guarantee against parser vulnerabilities.


## Native C++20 foundation

The native core now reads existing compiled packs, resolves dependency constraints, validates world entities, indexes tags and computes deterministic cross-mod schedules. The native inspector is a read-only diagnostic, not the gameplay or activation runtime. See [native migration and local build instructions](docs/native-port.md).

- Run `python -m tools.native_check` to build and test locally (C++20 and OpenSSL development library required).
- Run `python -m tools.native_check --sanitize` to repeat the checks with undefined-behavior sanitizer.

## Local prototype

- Run `python -m tools.life_demo` for a complete reference-game date and local package activation.
- Run `python -m tools.life_ui` (Python with Tkinter) to play Harbor Days and manage local mods. Optional trusted PNG decoding is disabled by default.
- Run `PYTHONDONTWRITEBYTECODE=1 python -m unittest discover -s tests -v` for local regression tests.

Authoring: [scripting](docs/scripting/README.md), [Python-shaped Safe Script](docs/scripting/script.md), [life content](docs/scripting/life.md), [game capability API](docs/scripting/life_api.md), [LLM guide](docs/scripting/LLM_AUTHORING.md). Mods can use bounded functions, loops, collections and conditional dialogue without access to executable Python or OS APIs. No native process sandbox or production C++/Godot integration yet. Remote source discovery and local installation are separate; the UI does not yet download Nexus/GitHub packages.

Run `python -m tools.life_demo --minigame` for the packed minigame and gift-transfer demonstration. The reference game now also supports a turn-based ring-toss minigame, inventory rewards, gifts, typed scripting APIs and pure dependency-checked cross-mod function exports.

All enabled mods share validated game-state write permissions. Optional [player-approved mod data storage](docs/scripting/mod_storage.md) allows a bounded engine-managed JSON vault, never raw filesystem access. Enable it from the local mod library and explicitly flush staged changes with Write mod data.
