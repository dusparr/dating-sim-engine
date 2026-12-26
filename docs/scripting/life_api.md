# Safe Script life capabilities (prototype)

The Life host adds game-specific capabilities to the restricted [Safe Script grammar](script.md). These are explicit, bounded engine calls, not Python objects or methods. A mod describes its own mechanics with JSON and script text embedded in JSON. Native code, Python imports, OS processes, arbitrary file/network access and dynamic execution are not supported.

The C++20 headless candidate implements these life capabilities and runs existing reference profiles. See [native migration](../native-port.md) for the portable syntax subset, test commands and host limitations. The desktop remains on the Python reference; the native runtime retains the existing version-2 save journal for shared-write profiles.

## Script hook placement

For an activity record in life.json, any of these optional fields accepts Safe Script:
- on_start: after the host starts the dialogue/activity/minigame and creates session state.
- choice_scripts: map of nodeID.choiceID to source. Each hook runs after the chosen dialogue's legacy actions, script, branch selection, world reactions, and typed choice effects; it cannot retroactively alter that branch.
- on_complete: after the activity's ordinary completion effects, before closing the session and advancing time. For a minigame it receives result and round in context.

All hooks run inside the existing atomic Game.command transaction. A rejected action rolls back scripts, state, items, relationships, clock, session cursor, RNG counter, and journal. All life hooks executed during one player command share the 8192-unit script fuel; world event dispatch retains its own limits. This prototype does not expose life builtins to standalone scripts or world rules. Those continue to use the original integer-state API.

Common context keys: player, partner, relationship (the stable partner->player tag entity), activity (runtime session ID). A choice script gets node and choice, a minigame choice gets round (1-based) and choice. on_complete gets result and round for minigames only. Missing context fields fail.

## Capability table

All IDs are exact strings. In the playable Game every enabled mod has the same read/write capabilities for any existing character and loaded stat, relationship and item definition. Integer-state keys must belong to an installed mod namespace, but need not belong to the caller. Host/runtime keys remain reserved. Definition identity and export dependency rules still apply. See [mod_storage.md](mod_storage.md) for the uniform policy and player-approved persistence.

| Function | Returns / semantics |
|---|---|
| get_stat(actor, stat_id) | Typed scalar: int, bool, enum or string. |
| set_stat(actor, stat_id, value) | Updated typed scalar; invalid range/type rejected. |
| add_stat(actor, stat_id, delta) | Integer-only update, must fit definition bounds. |
| get_relation(actor, target, dimension) | Directed integer; actor != target. |
| set_relation(actor, target, dimension, value) | Sets and clamps to relationship bounds, updates derived tags. |
| add_relation(actor, target, dimension, delta) | Adds and clamps; any existing distinct characters may be modified. |
| item_count(actor, item_id) | Nonnegative integer; absent item = 0. |
| add_item(actor, item_id, delta) | Adds signed integer; rejects underflow/overflow, removes zero stack. |
| transfer_item(source, target, item_id, count) | Positive count; atomic transfer between distinct existing characters; returns destination count. |
| inventory(actor) | Flat map of owned item IDs -> positive counts. Fails if more than 256 distinct items; use item_count for large inventories. |
| location_of(actor) | Current location ID, or empty string if offscreen. |
| characters_at(location_id, tag [, offset]) | Sorted matching character IDs at location. Tag is required; up to 256 results per page; offset 0..512. |
| find_characters(tag [, offset]) | Same, across loaded locations/worlds, including offscreen characters. |
| game_tick() | Absolute minute, within DSL integer range. |
| random_int(lo, hi) | Deterministic inclusive integer; seed/session/draw-based, max 4096 draws per activity. Not cryptographic randomness. |
| call_export(export_id, arg, ...) | Calls a pure exported function, see below. At most seven positional arguments after the ID. |

Queries are metered by scanned record count. Read calls do not expose host objects. Relationship changes use the shared tags and queue up to 32 distinct relationship notifications per hook, coalesced by actor/target/dimension and dispatched after the hook completes. Declarative life effects remain supported. A script cannot select arbitrary callbacks, invoke a native library, or enlarge its authority by calling an export. Optional vault_enabled/vault_read/vault_write/vault_delete are documented in mod_storage.md and require player opt-in for storage.

## Items

Add to life.json or an included document:

~~~json
{"items":[{"id":"example.flower","name":"Flower","max_stack":20,"tags":["GIFT"]}]}
~~~

Optional description is text (max 4096). Item IDs are owned; each character has a separate stack. Inventory starts empty; grant items using permitted effects or scripts. Maximum 20,000 nonempty (character,item) stacks across the game. Activity requirements/effects can use kind "item", e.g.:

~~~json
{"kind":"item","id":"example.flower","actor":"player","op":"ge","value":1}
~~~

For effects use set/add; bounds and reference validation enforced. Requirements and effects may reference any loaded item's count. A script issuing a gift should use transfer_item, not a pair of unrelated adjustments. Tags are metadata for item definitions; they do not automatically register item stacks as world entities.

## Pure cross-mod exports

The provider declares an export in its life data:

~~~json
{"exports":[{"id":"example.score","source":"def exported(n):\n    return max(0, n * 2)"}]}
~~~

Only top-level function definitions are permitted, with an entry function called exported and optional helper functions. No state reads/writes, context, life calls, external export calls, random, side effects or top-level execution. Pure scalar/flat collection arguments/returns. Same bounded call depth and shared instruction fuel as the caller.

A consuming mod declares the provider as a **direct manifest dependency** with a compatible version, then uses:

~~~python
points = call_export("example.score", 3)
set_state("consumer.points", points)
~~~

Same-mod exports need no dependency. A transitive dependency is not sufficient. The resolved profile supplies the direct dependency map; authors cannot synthesize one via scripts. Declaring a dependency lets the caller use the provider's pure API; it neither adds nor removes ordinary shared game-state write permissions. Export version compatibility is the package manifest's version constraint. Stateful services, export chaining and richer import syntax remain future work.

## Custom minigames

A generic, turn-based minigame is a life record:
- id, name, prompt, rounds (1..32 maximum player actions).
- variables: flat map (up to 32), local scalar defaults. Variables preserve exact scalar type and persist across turns; they are not shared global state.
- choices: 1..16 distinct choices with id, text, script. The player explicitly selects a choice; no automatic action loop.

An activity attaches the minigame using "minigame": "example.practice" and "dialogue": null. It cannot attach both dialogue and minigame. Each play starts a new local state. Ordinary activity time/requirements/effects apply. The same session can be saved/replayed, paused by interruptions, and resumed. No arbitrary rendering/shaders, external UI, or unrestricted timed actions.

In minigame scripts:
- game_get(name) reads a declared variable.
- game_set(name, value) sets it with exact original scalar type and DSL limits.
- game_finish(result) records a nonempty string (1..64 chars); cannot finish twice. On reaching the round limit without explicitly finishing, the result is "timeout".
- on_complete can inspect game_get and context("result"), and grant rewards conditionally. The world emits minigame.completed with result and round, then activity.completed. The desktop presents the prompt, current round, variables, and options.

The reference game adds Festival ring toss, which uses a pure export from the people pack, deterministic random throws, a reward item and a gift activity. Try locally with `python -m tools.life_demo --minigame`. Three steady throws reach six points and earn one token. Gift it to the partner to transfer the actual inventory item. See examples/life/social/games.json and activities.json. No native custom UI or real-time minigame API yet.

## Further security and compatibility

The interpreter remains a prototype; no independently verified process sandbox. OS isolation, parser/decoder fuzzing and resource controls are still needed before treating it as a hardened hostile-content system. Existing save fingerprints change when package content or dependency policy changes; no automatic migration. Local packed profile activation resolves package dependencies prior to enabling exports.
