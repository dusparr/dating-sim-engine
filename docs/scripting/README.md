# Declarative scripting reference (prototype v0.1)
This reference describes tools/mechanics.py, not a released runtime. Mods supply JSON data, optionally with embedded restricted DSL text, never executable Python or native code. The interpreter receives an initial state object and an array of actions and returns a new state. It does not load files, invoke external commands, access network resources, or expose arbitrary functions.

## State
Keys match ^[a-z][a-z0-9_.]{0,127}$; values are integers from -1000000000 to 1000000000 inclusive. Booleans are not integers. Missing keys read as zero. At most 4096 keys. Use namespaced keys such as example.npc.affection by convention; the standalone action interpreter does not enforce ownership. In Game, keys must belong to a loaded mod namespace, writable by any enabled mod.

## Instructions
Each instruction is an object with exactly the listed fields.
- set: op, key, value. Assign integer value.
- add: op, key, value. Add integer value to current value (zero if absent).
- if_ge: op, key, value, then, else. Compare current value >= value; execute the selected array. Both arrays must be present in authored content.
Actions execute in order. Default budget 1024 executed instructions, maximum nesting depth 16 (root depth zero). Overflow, unsupported operations or invalid executed instructions fail the event; original state remains unchanged. All branches are validated before execution. The static budget counts instructions in both branches; the default maximum is 1024 total. Validate an action file locally with `python -m tools.script_check path.json` (1 MiB limit, duplicate JSON keys rejected).

## Example
Initial state: {"example.npc.affection":4}
Actions:
```json
[
  {"op":"add","key":"example.npc.affection","value":2},
  {"op":"if_ge","key":"example.npc.affection","value":5,
   "then":[{"op":"set","key":"example.npc.route","value":1}],
   "else":[]}
]
```
Expected state: {"example.npc.affection":6,"example.npc.route":1}

## Other implemented prototype systems
See [world.md](world.md) for typed character/location definitions, tag queries, scheduling, reactive tag/action effects and conditional dialogue. See [events.md](events.md) for the legacy event registry. These features are not opcodes in the integer action array.

## Safe Script (separate, optional syntax)

See [script.md](script.md) for the bounded Python-shaped DSL now accepted in dialogue choices and world/event rules. It does not replace the existing integer action grammar. See [life.md](life.md) and [life.schema.json](life.schema.json) for typed stat definitions, directed relationships, maps, activities, local activation and saves.

## Unsupported in the integer action language
UI, strings as state values, random numbers, loops, functions, variable operands, arithmetic expressions and persistence are not implemented. Do not invent syntax for them. Neither language exposes eval, shell, network, raw filesystem, native imports or executable scripts. Life activity hooks can use the separate player-authorized [mod storage API](mod_storage.md). This is not a complete security boundary or stable API.

See actions.schema.json for machine-readable structure and LLM_AUTHORING.md for generation instructions.
