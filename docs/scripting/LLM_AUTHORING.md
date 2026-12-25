# Instructions for LLM-assisted mod authors
Use this file and README.md plus actions.schema.json as the authoritative prototype scripting contract. Read the current engine implementation if available. Treat planned features as unsupported.

When asked to generate a mechanic:
1. Identify initial integer state and namespaced keys.
2. Translate the mechanic into set, add and if_ge only.
3. Output a valid JSON action array, without comments or trailing commas.
4. Validate all branches against the schema; check maximum nesting, integer range, state size and total static instruction count across all branches separately. Run `python -m tools.script_check path.json` when local execution is available.
5. Provide initial state and expected final state as separate JSON objects, plus at least one boundary or failure case.
6. If a requested feature cannot be represented, explain the limitation instead of inventing an opcode.

Never output Python, JavaScript, Lua, GDScript, native binaries, shell commands or external calls as mod scripts. Do not claim tests passed unless actually executed. Namespace keys by author/mod convention; do not assume this enforces permissions.

Suggested prompt: "Using the Dating Sim Engine prototype scripting reference and action schema, generate an action array for a conversation that increases affection by 2 and unlocks a route at 5. Include initial state, expected final state, and a threshold test. Use only documented instructions."

Packaging: these arrays are authoring examples; automatic discovery and execution of action files inside installed packages is not implemented. Do not claim a generated package is playable.

For world content, use [world.md](world.md), [world.schema.json](world.schema.json), [conditions.schema.json](conditions.schema.json), [dialogue.schema.json](dialogue.schema.json) and [examples/world](examples/world). Use JSON includes for large definitions. World rules use their own effect grammar; do not put grant_tag, revoke_tag, interrupt or action into integer action arrays. Host permissions are external, never self-granted by authored JSON. Generate original content, test fixtures and expected event traces. Do not assume automatic package activation or graphics.
