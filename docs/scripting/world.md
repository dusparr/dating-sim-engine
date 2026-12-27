# Integrated world prototype (v0.1)

Use this reference with [world.schema.json](world.schema.json), [conditions.schema.json](conditions.schema.json), the [dialogue schema](dialogue.schema.json) and the [three-mod example](examples/world/). This is executable Python development tooling, not a released game or approved production sandbox. All mod inputs are data; no host callbacks or native code are accepted from packages.

## Documents and owner identity

A world JSON document contains any of `locations`, `characters`, `rules`, `includes`. Includes are root-relative file paths ending in .json (letters, digits, underscores, hyphens, slash). Shared includes load once; cycles fail. Includes cannot cross mod roots or use URLs. At most 64 files, depth 12, 2 MiB per file, 8 MiB overall. Duplicate JSON keys fail. `tools.world_loader` can load a stable local directory, a .dsmod, or the mod-prefixed section of a .dspack without extraction. Use `World` to validate the combined semantic records. A trusted host assigns owner IDs; they are not supplied by the documents. IDs must start with the owning namespace and cannot claim a longer installed namespace. Host, static and runtime namespaces are reserved.

## Entities and scheduler

Locations require id, world, tags, allow_ambient, capacity, required_character_tags, excluded_character_tags. Characters require id, world, tags, schedule. IDs and world names follow the action key grammar. A schedule entry has start and end (minute of day, half-open interval in 0..1440, start < end), priority and selector, and optional days (0 Monday through 6 Sunday, default all days). A selector combines an optional exact location with all_tags, any_tags, exclude_tags. With no positive selector use allow_all:true explicitly. Higher priority wins; ties follow definition order. Host advances a monotonic absolute minute clock. Eligible locations must share world ID, permit ambient visits, satisfy admission tags and have space. Free characters keep their previous location if still eligible; otherwise a seeded hash chooses a destination. Busy characters retain their location; no match leaves them offscreen. Placement is deterministic; the life host adds player travel and appointments (life.md). See city.json and people.json.

## Rules

Rules have id, trigger, priority, scope, condition, effects, plus optional script. Rule IDs are unique and owned. Scope "context" uses existing bindings; "nearby" runs once for each other character sharing the player's current location, binding $nearby. Nearby is determined from positions, not from mod-supplied claims. Conditions see the pre-event state and tag snapshot. Higher priority first, then rule ID, then sorted nearby IDs. Conditions support all/any, state_ge, tags (all_tags, any_tags, exclude_tags). A missing entity never matches. Host bindings omit the $ prefix. Effect references are stable IDs or $bindings.

Effects (world rules only, not integer action arrays):
- grant_tag: entity, tag, duration (positive minutes or null). Any registered entity may receive a grant in the playable Game; the standalone strict policy requires ownership or an explicit grant. Effective first grant queues tag.added.
- revoke_tag: entity, tag. Removes only the rule owner's grant; final removal queues tag.removed. Timed expiry likewise queues tag.removed when clock advances.
- interrupt: actor, target, activity, kind, policy (suspend/replace). Actor must be nearby, not already in the old activity; target must participate. In Game all packages can request eligible interruptions; the standalone strict policy requires host permission. One valid winning request per event; uses existing activity arbitration. Queues activity.interrupted with actor, target, activity (replacement), previous_activity.
- action: actor, target, capability. Requires colocated distinct characters; the standalone strict policy additionally checks host permission. Returns a logical action record; queues action.completed for downstream rules. Does not execute native code, render animation or apply intrinsic physical effects. Each identical rule/actor/target/capability combination is emitted once per dispatch chain.

Optional Safe Script runs after rule matching and before its effects; see script.md. In Game any installed mod namespace is writable, while the standalone strict policy checks ownership. One shared script budget applies to the cascade. Events run FIFO; conditions are evaluated before effects within a single event. Equal interruption priorities preserve rule/nearby order. Follow-ups inherit context; expiry events provide only entity and tag. Budget: 32 events, 65,536 work units (256 per condition evaluation), 128 requests per event, 256 rules, 512 characters and 512 locations. A failure rolls back the full transaction. Bulk expiry or crowded scenes can exceed budgets and fail; a production runtime needs batched scheduling and more efficient query evaluation. Do not rely on indefinitely recursive events.

## Dialogue

The optional choice condition uses the same condition syntax in addition to existing integer requires. A trusted host starts a conversation with an Activity, owner, nodes, starting ID and player ID. The playable Game accepts integer writes to any loaded mod namespace; the standalone strict policy checks the dialogue owner's longest installed namespace. Foreign reads are allowed. Choices reevaluate conditions, apply integer actions and dispatch conversation.choice atomically. Suspended conversations retain the next node and cannot accept choices until resumed. Terminal choices finish and remove the session. Host controls finish/resume; resume requires colocated, free participants. The life host adds a simple GUI, profile activation and replay saves (life.md).

## Try locally

From engine root, run `python -m tools.world_demo`. The original-character fixture has independent city, people and social documents. At 08:00 all three characters appear at a school from another mod; a conversation choice triggers jealousy, grants ANGRY, suspends the conversation, and emits a permitted slap action record. This standalone demo retains the strict host policy for permission tests. Playable Game profiles use identical in-game permissions for all enabled mods (mod_storage.md). Run `python -m unittest discover -s tests` for regression coverage.

## Limits

The life host supports local package activation and directed relationship entities. No remote installation in the GUI, semantic compilation, arbitrary custom entity classes or production C++ integration. Host data, package identity, and pack cache must be trusted and stable; untrusted media decoding remains out of scope. JSON Schema describes structural syntax; semantic validation, budgets, namespacing, references and permissions remain runtime checks. Python classes and files are not part of the mod language; the restricted Python-shaped script grammar is documented separately.


## Life-host events from declarative systems

The life host additionally dispatches `panel.action` after a successful
interactive panel control (player, panel, control; no raw input in trace)
and `encounter.occurred` after a matched dynamic encounter (player, actor,
target, location, encounter, relationship; activity and partner for active
conversation encounters). These event IDs are available to ordinary world
rules with the existing conditions, Safe Script and effect grammar.
`relationship.changed` is also emitted when an encounter changes a directed
dimension; it adds dimension and entity (relationship entity ID).
See life.md for bounds, cooldowns, eligibility and replay semantics.
