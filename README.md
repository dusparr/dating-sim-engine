# Dating Sim Engine

Mod-first simulation platform. Game content and dating mechanics are data-defined packages. C++20 core, SQLite index, planned Godot presentation.

Default registry: https://github.com/dusparr/dating-sim-github-locations

Development policy: no runners (hosted or self-hosted), Actions workflows, artifacts, binary releases or paid infrastructure until explicitly authorized. Local tests only; report actual results.

Security: no executable mod scripts, native plugins, arbitrary filesystem/network access, or engine resource loading from mods. Validate archives and metadata before activation; isolate decoding and enforce budgets. No guarantee against parser vulnerabilities.
