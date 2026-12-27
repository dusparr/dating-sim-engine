# Life-session prototype

The original reference game Harbor Days demonstrates three independently packaged mods: town, people, and social. Install and play via `python -m tools.life_ui` (Python with Tkinter), or run `python -m tools.life_demo` for a headless end-to-end coffee date. The native C++20/Godot desktop host is the primary playable target; the Python desktop remains a reference.

## Content contract

Each mod may contain `world.json` (see world.md) and `life.json`. Either can include more same-mod JSON documents using the existing root-relative includes array. No files are interpreted as native executable code. The [life schema](life.schema.json) describes the structural contract; runtime validation also validates owner identity, references, types, limits, ranges and dependencies.

Each life document can contribute these optional arrays (256 rows per group per mod, 512 per group across the profile):
- stats: namespaced id, name, type, default. Integer types require min/max, enum types require values, bool/string have no extra fields. Integers bounded to +/- 1e9, enum max 64 distinct strings, string default/value max 256 chars. Values are per character; absent values read the declared default.
- relationships: id, name, min, max, default, tags (threshold rows with min, tag). State is directed actor -> target; the reverse direction is separate. Values saturate to the dimension bounds. The host generates a stable runtime relationship entity for a pair, with threshold tags shared by the universal tag service. Changes dispatch relationship.changed; this is not itself a tag.added event.
- routes: id, from, to, minutes (1..1440); endpoints must exist in one world. Directed links; reverse travel requires another route.
- activities: id, name, minutes (1..720), location selector, partner_tags, requires, effects, dialogue (ID owned by same mod, or null), appointment_only, tags, optional choice_effects, choice_scripts, on_start, on_complete, and minigame (instead of dialogue). Eligibility uses real placement, admission selectors, requirements, and partner tags. A mod can define activities across other mods' locations and characters by reference/tag.
- items: id, name, max_stack, tags, optional description; per-character stacks, zero by default.
- exports: id, source; pure reusable functions.
- minigames: id, name, prompt, rounds, variables, choices; turn-based player selections.
- dialogues: id, start (node ID), nodes (dialogue schema). Choices may loop. Optional script uses the restricted integer state API; optional branches select the next node after actions and script. Typed choice effects are applied by the life host separately.
- presentation: id, entity (same owner), name, optional color (#RRGGBB), portrait/background and expressions map (tag -> path). Image paths are same-mod assets/*.png with safe path grammar. Engine checks referenced files; GUI uses text/color fallback. Optional ambience points at same-mod assets/*.wav for location records (PCM16; mono/stereo; 8–48 kHz; 60 seconds maximum; 4 MiB encoded maximum). Native Godot uses a separate resource-limited worker to decode static noninterlaced PNG and PCM WAV into raw buffers. Decoding is off by default; this is not a full OS security sandbox. Python validates the ambience field but does not play it.
- starts: id, name, player (same owner), location (same world), tick (absolute minutes since Monday at 00:00).

The effect or requirement object includes kind (stat/relationship/item), id, actor (player/partner), op, value; relationship also requires target (the opposite actor). Requirements use eq/ge/le; ordering only for numeric values. Effects use set/add; add only on numbers. Effects may write any loaded dimension, stat and item definition. All enabled mods have the same game-state permissions. Items are nonnegative stack counts; overflow/underflow rejects the operation. Integer stat changes outside bounds fail rather than clamp; relationship changes clamp. choice_effects maps nodeID.choiceID to effect arrays; combined keys must be unambiguous. Cross-mod reads are allowed. Activity effects execute on successful completion; booked date is then marked used and activity time advances.

## Clock, travel, calendar

Tick 0 is Monday at midnight. Character schedule rules may specify days [0..6] (default every day) in addition to minute-of-day windows. Follow directed routes or wait; busy characters stay in place. The player is pinned to their current location while free NPCs are rescheduled. Travel consumes time and requires an eligible destination.

Appointments must be booked 1..10080 minutes ahead; no overlapping bookings including a 30-minute arrival window. Eligibility is checked at booking and start. The partner's schedule is not overridden; attend while both characters are at the chosen location, within the arrival window and still eligible. Appointments can be missed. This is not a full NPC pathfinding or invitation system.

## Packaging and activation

Import a local source folder or .dsmod in the GUI. Installed packages are copied to a private, hash-keyed cache and verified; no extraction or native execution. Activate selected versions with a starting scenario ID. Resolver includes dependencies and rejects ambiguous content identities. The manager creates a locked .dspack, validates the full game before atomically replacing the active profile pointer, and preserves the old profile on failure. Cross-mod game-state writes, tag grants and eligible action/interrupt effects are uniformly allowed; external storage remains disabled until the player authorizes a folder. Internet source adapters, signatures, permission editor, native decoder sandbox, and semantic high-performance compilation remain separate tasks. Local hash checks alone do not establish publisher trust.

## Saves

Version 2 saves are JSON journals (up to 1 MiB and 1,024 commands). They contain the exact profile fingerprint, start, seed, and optional starting vault snapshot (no path or grant); replay validated commands against the same content to resume, including mid-dialogue. Save writes are atomic, no pickle/native deserialization. The native manager supports explicit review-and-copy migration of non-vault v2 journals to the currently active profile. Version 1 and vault-bearing saves are not migrated; long sessions beyond the command cap remain unsupported. The journal is not proof against a player's own save edits.

## Try the reference

Install the reference game in the desktop menu, use Harbor Station -> Seabrook College, chat with Alma, then book the Coffee date at Lantern Café at day 1, 12:15. Travel there and wait. Choose the affectionate line. The headless demo reaches 13:00 with 15 directed affection, 25 money, and a completed appointment. The example also contains a Park walk, a second adult character, a weekly schedule, a looping chat choice, and a Safe Script counter.

## Expanded game scripting
See [life_api.md](life_api.md) for capability names, lifecycle and permission rules, pure exported functions, deterministic RNG, and the custom turn-based minigame schema. The reference includes Festival ring toss at Seabrook College and a transferable festival token reward. The GUI uses bounded native widgets, not mod-authored UI code. See the declarative panels below.


## Quest journal and read-only panels

Optional life.json groups `quests` and `panels` are validated before activation.
At most 64 records of each kind per profile; IDs must belong to their mod and
be unique among life records. Conditions use the existing conditions.schema.json
grammar. The only dynamic binding supplied by these views is `$player`;
literal entity IDs are also supported. No new scripting powers are granted.

```json
{
  "quests": [
    {
      "id": "author.guest.introduction",
      "name": "Meet Robin",
      "description": "Get to know a new acquaintance.",
      "objectives": [
        {"text": "Finish the conversation", "condition": {"op": "state_ge", "key": "author.guest.met", "value": 1}}
      ]
    }
  ],
  "panels": [
    {
      "id": "author.guest.status",
      "name": "Robin's route",
      "rows": [
        {"label": "Introduction complete", "kind": "state", "key": "author.guest.met"},
        {"label": "Tip", "kind": "text", "value": "Visit the café."}
      ]
    }
  ]
}
```

A quest has 1–8 objectives. Optional `visible_if` reveals the quest permanently
when true. Each objective latches complete when its condition is true while
the quest is visible; all completed objectives finish the quest. Evaluation
occurs on initialization and after each successful game command, not between
individual script statements. Use existing gameplay effects to set objective
state; quest completion does not run scripts or grant rewards by itself.

A panel has 1–12 read-only rows. Optional `visible_if` is evaluated dynamically.
Row kinds: text (value, up to 1024 characters), state (key, loaded namespace,
missing means 0), stat (id, player's typed stat), item (id, player's item
count). Labels and names are plain text. Unknown fields, unrecognized row
kinds, actions, custom HTML, native widgets or executable snippets are rejected.

The host records up to 64 recent dialogue/minigame lines and player selections,
including conversation loops. Quests and history are reconstructed from the
existing v2 save journal; failed commands never change them. Empty new groups
do not alter fingerprints of existing v2 saves. The Python reference exposes
the same read-only journal data via Game.journal_view(); the Godot frontend
displays it. The Python reference desktop has not been extended with these
new views.
