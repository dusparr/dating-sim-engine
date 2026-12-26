# Dating Sim Engine

Mod-first simulation platform. Game content and dating mechanics are data-defined packages. C++20 core, SQLite index, planned Godot presentation.

Default registry: https://github.com/dusparr/dating-sim-github-locations

Development policy: no runners (hosted or self-hosted), Actions workflows, artifacts, binary releases or paid infrastructure until explicitly authorized. Local tests only; report actual results.

Security: no executable mod scripts, native plugins, arbitrary filesystem/network access, or engine resource loading from mods. Validate archives and metadata before activation; isolate decoding and enforce budgets. No guarantee against parser vulnerabilities.


## Local prototype

- Run `python -m tools.life_demo` for a complete reference-game date and local package activation.
- Run `python -m tools.life_ui` (Python with Tkinter) to play Harbor Days and manage local mods. Optional trusted PNG decoding is disabled by default.
- Run `PYTHONDONTWRITEBYTECODE=1 python -m unittest discover -s tests -v` for local regression tests.

Authoring: [scripting](docs/scripting/README.md), [Python-shaped Safe Script](docs/scripting/script.md), [life content](docs/scripting/life.md), [game capability API](docs/scripting/life_api.md), [LLM guide](docs/scripting/LLM_AUTHORING.md). Mods can use bounded functions, loops, collections and conditional dialogue without access to executable Python or OS APIs. No native process sandbox or production C++/Godot integration yet. Remote source discovery and local installation are separate; the UI does not yet download Nexus/GitHub packages.

Run `python -m tools.life_demo --minigame` for the packed minigame and gift-transfer demonstration. The reference game now also supports a turn-based ring-toss minigame, inventory rewards, gifts, typed scripting APIs and pure dependency-checked cross-mod function exports.
