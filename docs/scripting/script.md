# Safe Script: Python-shaped, engine-defined language (prototype)

Safe Script is **not Python**. Authors may use familiar syntax, but the engine parses a restricted grammar, validates the whole syntax tree and interprets only explicitly supported constructs. No Python bytecode, eval, exec, imports, object attributes, host callbacks, native modules, subprocesses, filesystem, network or dynamic loading are available. The Python prototype uses ast.parse for parsing only; a C++20 interpreter is also implemented as a headless candidate. Independent security review is still required. Use the portable grammar and [native migration notes](../native-port.md#script-portability) when authoring; Python-only syntax spellings are not guaranteed to port.

## Authoring

In a dialogue choice, add an optional JSON string named `script`. Keep the existing required `actions` array (can be empty). World rules may likewise include `script` alongside their required `effects` array (can be empty). The standalone EventRegistry accepts the same field. There is no automatic execution of loose .py or text files.

~~~json
{
  "id": "practice",
  "text": "Practice a little more.",
  "requires": [],
  "actions": [],
  "script": "def gain(level):\n    return level * 2\nfor level in range(1, 4):\n    add_state(\"example.training\", gain(level))",
  "next": "hub"
}
~~~

The script increases example.training by 12. In the playable Game, example must be an installed mod namespace; all enabled mods may modify that key. The plain script API uses the existing integer dictionary. The life host separately supports typed stats, directed relationships, inventory, character queries, pure exports, deterministic randomness and minigames in life activity hooks; see [life_api.md](life_api.md).

## Implemented syntax

- Local assignments and augmented arithmetic assignments; ASCII names with up to 64 characters, no double underscores. Local names cannot shadow builtins or declared functions.
- Signed integers in [-1,000,000,000, 1,000,000,000], bool, Unicode strings up to 1024 characters. No floats, bytes, None or implicit integer conversion of booleans.
- Flat lists and string-keyed maps, at most 256 elements each. Members are scalar values only (no nested collections or object references). Read with index/key syntax; negative sequence indices work. Collections are read-only values; use append/put to create a changed copy.
- Integer +, -, *, //, %, unary +/-; + also concatenates strings. No exponentiation or collection replication. Errors on overflow/division by zero. Comparisons ==, !=, <, <=, >, >=, in, not in. Ordered comparisons require compatible integers or strings; equality is type-sensitive at the top level. Membership and nested scalar comparisons use bounded collection values. and/or short-circuit and return operands as in Python; not returns bool.
- if/elif/else; for over list, string, map keys or range; while, break, continue, pass. No loop else, comprehension, generator, exception handling or async.
- Top-level def with zero to eight positional parameters. No decorators, annotations, default arguments, nested functions or first-class functions. Functions have isolated locals, do not capture top-level variables; pass values explicitly. return returns a value, and an omitted return returns False. Calls may recurse but are bounded.
- Comments and indentation follow Python syntax. Unknown nodes, calls and statements are rejected even in hidden branches. Runtime type, reference or permission errors roll back the whole enclosing host action.

## Builtins

| Function | Behavior |
|---|---|
| get(key) | Read integer game state, zero if absent. Foreign reads permitted. |
| set_state(key, value) | Set integer state in a loaded mod namespace; host checks policy. Returns new value. |
| add_state(key, delta) | Add integer delta; same permission; returns new value. |
| context(name) | Read an available trusted host context scalar. No dollar prefix; unavailable keys fail. |
| has_tag(entity_id, tag) | Query effective tag on a world entity, false if absent. Requires world host. |
| range(stop), range(start, stop), range(start, stop, step) | Flat sequence of at most 256 integers. |
| len(sequence_or_map) | Length. |
| abs(integer), min(a, b, ...), max(a, b, ...) | Integer helpers; min/max accept one to eight arguments. |
| append(list, scalar) | Return new list with value appended. |
| put(map, string_key, scalar) | Return new map with updated key. |

There is no generic call-by-name, reflection, class construction, mutable shared object, or access to the host's object model. Builtins are explicitly dispatched in tools/safe_script.py and src/script.cpp; the native life host registers only the fixed capability list in src/life.cpp. Only the host supplies the state write check and context. Without a host check, writes fail. Playable Game uses a uniform policy: any installed mod namespace is writable by any enabled mod, with host/runtime namespaces reserved. The standalone World and EventRegistry retain optional historical owner-restricted policies. Authors cannot grant themselves filesystem privileges. See mod_storage.md.

## Dialogue control flow

A choice goes to its `next` node or ends with null. Any node may be revisited, including itself. An optional `branches` array (up to 16) provides ordered conditional destinations; each object has `condition` (the existing condition grammar) and `next` (node ID or null). After actions and script, evaluate conditions against updated integer state and current tags; take the first match, otherwise the normal next. Branches require the world tag store. The user must still select a choice; no unbounded automatic dialogue traversal.

## Limits and execution

16 KiB UTF-8 source, 1,024 AST nodes, 32 AST depth, 8,192 metered work units, 16 active calls, 64 locals per frame, 4,096 global integer keys, plus stated value limits. Legacy actions run first, then the script. Matched world rules run their script before their ordinary effects; all rule matches for one event use the earlier snapshot. The same script fuel is shared across each world dispatch cascade or EventRegistry dispatch. Loop iterations, calls, expressions and bounded collection operations consume fuel. State changes are transactional; a budget failure or forbidden write rejects the operation without keeping partial results. Scripts cannot schedule arbitrary OS tasks.

These are logical limits, not a proven OS sandbox. The trusted host still handles package parsing, save parsing and media decoding. Production needs process isolation, OS-level resource/time limits, fuzzing and security review. No unrestricted executable mods, even on opt-in.

## Planned; do not author against yet

Stateful cross-mod services, event/conversation call and return with a bounded continuation stack, richer collection types, richer native minigame layouts and real-time inputs, migration and version negotiation. Pure exports and bounded turn-based life minigames are implemented in the separate life API. All must use explicit game capabilities, not host runtime access. No raw filesystem, sockets, generic HTTP, executable loading, or native FFI on the roadmap. Opt-in engine-managed JSON storage is documented in mod_storage.md.

Validate the embedded source locally using `validate_script` in tools/safe_script.py or run the tests. JSON Schema validates the surrounding JSON and string size; it cannot validate script syntax or authority. Use [LLM_AUTHORING.md](LLM_AUTHORING.md) when generating mods.
