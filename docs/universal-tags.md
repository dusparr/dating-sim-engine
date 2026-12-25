# Universal tags and reactive interactions (proposal)
Tags are queryable on every tagged entity or context: characters, locations, items, relationships (directional subject/object), conversations, actions, events and world state. Shared uppercase vocabulary plus namespaced custom tags. Tag presence is a predicate, not automatic behavior or permission.

## Sources and lifetime
Static definitions, explicit runtime grants, derived predicates, scoped grants and timed grants. Track source/owner and expiry per grant; effective presence is true while any valid grant exists. Removing one's own grant must not remove another source's grant. Save durable grants by stable IDs; rebuild derived tags. Scope conversation and relationship tags to their actual instances. Bound counts, names and lifetime. No arbitrary code predicates.

## Queries
Proposed has_tags/all, any_tags, lacks_tags and boolean composition; bind entities through bounded typed selectors, including nearby actors, participants, directed relationships and current location. Explicitly define missing references as nonmatches, including negation unless existence is checked. Expose tag queries in dialogue availability, events, schedules, placement, item use and generic mechanics. Static index plus dynamic overlay; invalidate on changes.

## Reactive events
Emit tag.added/tag.removed on effective presence transitions, not duplicate grants. Expose conversation lifecycle and action events with typed context. Example: a nearby angry jealous character reacts to a flirting conversation by requesting an interruption and a slap action targeting the player. This is a proposed interaction, not a hardcoded tag effect. Host validates proximity, actor availability, action capability and permissions. No arbitrary mutation of other mods' entities. Use queued dispatch, deterministic ordering, bounded cascade depth and total work, cooldowns, deduplication and transactional rollback. Avoid firing recursively on every frame.

## Interruptions
Conversation controller supports proposed interruption requests, priority arbitration, suspend/resume/replace/end policies, and explicit safe interruption points. Only one accepted interruption per arbitration step. Preserve conversation state and stable participant IDs. Action requests resolve through registered capabilities, with fallback if animation unavailable. Tag alone does not authorize interruption or action.

## LLM documentation and compiler
Publish shared tag glossary with semantics and examples; custom tags namespaced; do not assume synonyms imply each other. Document grant ownership, queries, context bindings, event contracts and validation errors. Compile static tags and selectors to indexes; dynamic tags update overlay. Preserve provenance and diagnostic traces. All syntax and features here are proposed, not implemented. No runners or artifacts.
