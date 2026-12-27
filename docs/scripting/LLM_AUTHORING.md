# Instructions for LLM-assisted mod authors
Use this file and README.md plus actions.schema.json as the authoritative prototype scripting contract. Read the current engine implementation if available. Treat planned features as unsupported.

When asked to generate a mechanic:
1. Identify initial integer state and namespaced keys.
2. Translate the mechanic into set, add and if_ge only.
3. Output a valid JSON action array, without comments or trailing commas.
4. Validate all branches against the schema; check maximum nesting, integer range, state size and total static instruction count across all branches separately. Run `python -m tools.script_check path.json` when local execution is available.
5. Provide initial state and expected final state as separate JSON objects, plus at least one boundary or failure case.
6. If a requested feature cannot be represented, explain the limitation instead of inventing an opcode.

Never output executable Python, JavaScript, Lua, GDScript, native binaries, shell commands or external calls as mod scripts. The restricted DSL is Python-shaped source embedded in JSON, not Python code: use it only as documented in script.md. Do not claim tests passed unless actually executed. Namespace keys by author/mod convention; do not assume this enforces permissions.

Suggested prompt: "Using the Dating Sim Engine prototype scripting reference and action schema, generate an action array for a conversation that increases affection by 2 and unlocks a route at 5. Include initial state, expected final state, and a threshold test. Use only documented instructions."

Packaging: these arrays are authoring examples; standalone action files are not executed automatically. The local manager loads validated world.json and life.json records from installed packages; test a full profile before claiming playability.

For world content, use [world.md](world.md), [world.schema.json](world.schema.json), [conditions.schema.json](conditions.schema.json), [dialogue.schema.json](dialogue.schema.json) and [examples/world](examples/world). Use JSON includes for large definitions. World rules use their own effect grammar; do not put grant_tag, revoke_tag, interrupt or action into integer action arrays. All enabled packages in playable Game share the same validated gameplay permissions. External persistence is player-granted, never self-granted by authored JSON. Generate original content, test fixtures and expected event traces. For a playable package, also read [life.md](life.md), [life.schema.json](life.schema.json), and the original example under ../../examples/life. Use local Manager activation and actual tests to verify dependencies and semantic validation.

## Safe Script authoring
Use script.md as the language authority; keep embedded scripts small, deterministic, and bounded. To target both runtimes, use the portable syntax in [native-port.md](../native-port.md#script-portability) (space indentation, decimal integers, single/double quotes, one statement per line). Run python -m tools.native_check for the local native parity suite. Preserve required legacy actions/effects arrays, even if empty. Never request raw host filesystem/network, Python imports, shell, native plugins, reflection or dynamic execution. Use optional vault calls in mod_storage.md for player-authorized bounded data storage. Scripts can read integer state, write any loaded mod namespace (never reserved host keys), query a supplied context/tag store and use documented bounded locals, conditions, collections, loops and functions. Typed life stats, directed relationships and inventory can use effect records or life activity hooks using [life_api.md](life_api.md). Verify forbidden constructs and failure rollback in addition to happy paths. For reusable functions, declare local top-level def; pure exports are now supported by life_api.md, with direct manifest dependencies; stateful cross-mod exports and continuations are not available yet.

For new game mechanics, read life_api.md and life.schema.json. Generate a bounded minigame record plus an activity, declare all variable defaults, attach via minigame with dialogue null, and use only documented life capabilities in on_start, choice_scripts, minigame choices or on_complete. Validate full packages and test permission denial, timeout, save/replay, rollback and deterministic outcomes.

For playable mod manifest IDs use lowercase dot-separated alphanumeric components starting with a letter, at most 100 characters, and avoid a first component of runtime, static or host. The registry manifest grammar accepts some identities (e.g. hyphenated names) that the current shared gameplay/state-key namespace rejects at activation. Use the intersection for portable new mods.

## Validate a generated mod without touching a player's save

Use the local native author check after building the trusted host:
`python -m tools.mod_check --engine build/Release/dating_manager.exe --root "sample.guest=*" --start sample.people.harbor examples/life/town examples/life/people examples/life/social examples/life/guest`.
Supply all dependencies as folders or .dsmod packages. This creates an
isolated temporary library, installs and previews the selected roots, and
prints JSON (ok, phase, error, dependency hints, selected package digests,
scenarios and record counts). A nonzero exit means validation failed. A
profile with no start can be a valid reusable content library; pass --start
when testing an actually playable scenario.


## Authoring quest journals and mod panels

Use the `quests` and `panels` arrays in life.json (see life.md and
life.schema.json). Define conditions only with the documented tag and
integer-state predicates; use `$player` or literal entity IDs. Quest reveal
and objective completion latch after successful commands. Panels have text/state/stat/item rows and optional validated controls described below. Do not invent commands, widget code, reward hooks, or HTML. Any actual gameplay effects remain in validated
activities, dialogue choices or world rules. Generate initial and completed
state cases, a failing condition, and a save/replay test.

For a starter package use `python -m tools.mod_wizard --gui` (trusted local
authoring tool, not mod code). It creates manifest.json, world.json and life.json
in a new directory; then run the native author check with all dependencies.


## Interactive panels, relationships, and encounters

Use only the `controls`, `relationship_seeds`, and `encounters` contracts
in life.md and life.schema.json. Panel controls support button, int, select,
and text; base Safe Script can read `context('input')`, mutate validated
integer state, and check tags. Do not assume activity/minigame capabilities
or grant external storage through panels. Use real directed character IDs
and existing dimension IDs for relationship seeds. Duplicate seeds fail.
Encounters are evaluated at command boundaries, use explicit actor/target
and location tags, have a bounded game-minute cooldown, and may update
directed relationships or dispatch a rule-driven interruption. Never invent
continuous background threads or unbounded time-step simulation.

Use `python -m tools.conversation_editor` for a trusted visual graph editor,
or pass a life JSON document to open it. The graph shows fallback and
conditional links including cycles. The editor validates changes and saves
a new copy; run the full profile author check to validate referenced state
namespaces, dependencies and activity hooks. Guided relationship effects can be attached to activities in the same opened document; for separate include files or other typed life effects, edit the appropriate activity record.
