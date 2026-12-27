# Native local mod library and compiled profiles

The C++20 trusted host service in dating/manager.hpp manages a private local
library. The dating_manager command-line program is a development/authoring tool
and is not exposed to Safe Script. It does not require Python at runtime.
SQLite 3.35+ and OpenSSL Crypto are build/runtime dependencies; use a supported
and patched version of each library. Python is needed only for the parity test
suite and the separate reference toolchain.

## Example (Windows)

After the local MSVC/CMake build, run from the engine repository. Choose a
dedicated writable directory on a local drive; do not use a shared or mod-writable
directory, cloud-sync junction or the root of a drive.

```powershell
$engine = ".\build\Debug\dating_manager.exe"
$library = "$env:LOCALAPPDATA\DatingSimEngine\native-library"
& $engine $library pack-install examples/life/town
& $engine $library pack-install examples/life/people
& $engine $library pack-install examples/life/social
& $engine $library list
& $engine $library versions sample.people
& $engine $library dependents sample.town
'{"sample.social":"*"}' | & $engine $library plan
'{"sample.social":"*"}' | & $engine $library activate sample.people.harbor 0
& $engine $library active
& $engine $library snapshot
'[]' | & $engine $library save first_day
& $engine $library saves
& $engine $library restore first_day
```

The native host returns JSON, including the selected mod IDs, versions and
SHA-256 digests. The mod IDs in this example refer to the bundled original
reference game. On Linux, use the native executable path instead.

Commands:

| Command after library path | Behavior |
|---|---|
| install PACKAGE | Copy a selected pre-packed .dsmod into staging, validate and install |
| pack-install DIRECTORY | Compile a selected author directory, validate and install |
| list | Read the local SQLite index |
| versions MOD_ID | Index lookup, highest numeric version first |
| dependents MOD_ID | Index lookup for installed manifests that directly require that ID |
| plan | Read root constraints from stdin as a JSON object, resolve installed candidates and return a lock selection |
| activate START SEED | Read roots, resolve, validate selected packages, compile or reuse a profile, construct a game and publish active metadata |
| active | Return active metadata only after checking compiled bytes against their digest |
| snapshot | Reconstruct the active game's initial state from its compiled package |
| refresh | Explicit all-or-nothing rebuild of the installed index from the package cache |
| saves | List managed save slots and their original profile digests |
| save SLOT | Start the active game, replay a JSON command array from stdin, and save into a named slot (development CLI); live UI hosts save their actual game using the native API |
| restore SLOT | Reconstruct the saved game with its exact original compiled profile; return snapshot without switching the active profile |
| import-save SLOT PROFILE_SHA | Validate an existing version-2 save JSON from stdin against the selected cached compiled profile, then publish |
| export-save SLOT | Emit the stored version-2 JSON after checking its SHA-256 |

No command invokes mod code as a native process, extracts an archive, opens mod-supplied host filesystem paths or executes mod-provided SQL. The trusted registry host additionally supports bounded, player-approved GitHub downloads. See [remote sources and desktop presentation](native-frontend.md).

## Library layout

```text
native-library/
  manager.sqlite
  packages/
    <package-sha256>.dsmod
  compiled/
    <profile-sha256>.dspack
  saves/
    <save-sha256>.json
```

Publish a mod simply by distributing the .dsmod file created by pack-install.
Its name in packages is the SHA-256 of its contents. The directory and contained
files are selected by the trusted host; a mod cannot choose its destination.

- SQLite schema version 3 (transactional migration from versions 1 and 2) stores package identities, canonical manifest JSON,
  direct dependency rows keyed by package digest, a reverse-dependency index,
  compiled-profile mappings, and one active profile (digest, scenario start,
  seed), and saved-game slots pointing to immutable save and profile blobs. Identity is unique by mod ID and version. Different bytes claiming
  that same identity are rejected instead of silently replacing a release.
- Catalog queries do not reopen packages. Resolution reads bounded manifest
  metadata; selected source files are checked against their digests and
  manifests before activation. SQLite values are bound, not concatenated into
  SQL. SQLite extension loading and trusted schema execution are disabled,
  defensive mode is enabled, and the DB is never imported from a mod.
- All files are content-addressed. Index entries are not proof of origin, and
  SHA-256 integrity does not authenticate publishers.
- The native pack compiler uses the existing DSPACK01 format, ASCII canonical
  JSON index and sorted entry order. It streams blobs in 64 KiB chunks,
  deduplicates equal digest/length blobs, and does not extract or accumulate an
  entire archive in memory. Per-source reads, total length, names, entries and
  manifests are bounded. Distinct same-case-folded names are rejected.
- A compiled lock is canonicalized and hashed with the container compiler
  version. A previously compiled profile for the same lock is reused
  after checking its digest and lock and constructing a valid game. The seed
  and starting scenario do not alter the compiled bytes. A missing compiled
  blob can be deterministically regenerated; a corrupt existing one fails
  closed rather than being silently replaced.
- A selected mod can be data-valid at install time yet fail semantics in a
  profile: its dependencies may be missing, referenced characters absent, or
  its scripting invalid. For a playable mod ID, choose lowercase dot-separated alphanumeric components starting with a letter, at most 100 characters, and avoid runtime/static/host as the first component. The current manifest grammar also accepts some hyphenated or digit-leading identities that the shared gameplay namespace grammar rejects at activation; this remains a compatibility limitation. Activation validates the complete game before
  committing the active slot. SQLite transactions serialize cooperating
  manager writes. A failed resolution, install, compile or activation does
  not publish changed index/active metadata. A crash after a file publish and
  before database commit can leave an unindexed cache blob; refresh can
  recover it. Directory flush is best-effort; this is not a proof of
  crash/power-loss durability or an adversarial filesystem transaction.

## Managed save slots

A save slot is an explicit host-selected identifier (1–64 lowercase ASCII
letters, digits, hyphens or underscores). Slot names never become filenames;
the save bytes are stored under their SHA-256. The service verifies the original
compiled profile digest, reconstructs the game by replaying its bounded v2
journal, writes a flushed staged file and commits the slot pointer in SQLite.
A failed save/import leaves any earlier slot untouched. Identical save
documents deduplicate, and overwriting a slot does not erase other slots or
delete older blobs. Cached compiled profiles must be retained while saves
reference them; safe garbage collection remains future work. Restoring a slot
does not mutate the active profile, install mods, or replay against a newer
profile even if it contains the same mod IDs.

The CLI is a trusted testing tool, not a player-facing GUI: save starts a new
game with the active profile and applies the supplied commands. A native UI
will call ModManager::save_game for its live game and original profile digest.
The CLI restoration/import path denies vault-bearing save documents. A live
host may save an already authorized vault snapshot and may restore with
explicit fresh player authorization; the host must still validate the actual
approved vault and determine whether it can synchronize. Managed saves do not
store a filesystem grant/path and never read or write the external mod vault.
No automatic slot save or overwrite is exposed to mods.

## Compatibility and migration

Native and Python use the same package and profile formats. A separate native
library may adopt existing Python-written content-addressed .dsmod files by
copying them into its packages directory and running refresh. Then select and
activate roots in the new host. The Python reference uses active.json, whereas
the native host uses SQLite; they must not concurrently manage the same
directory. Python can open a native-generated .dspack directly; no mod or save
format change is introduced. Saves still use the preexisting v2 journal format and the native host supports managed slots. Native and Python can exchange those v2 JSON bytes when the correct compiled profile is available; the GUI save picker and vault authorization flow remain separate work.

## Budgets and trust assumptions

- 512 installed package identities and 16 MiB of canonical manifest metadata.
- 128 selected mods; existing bounded dependency solver, including resolution
  across finite dependency cycles. 1,024 cached lock mappings; 256 named save slots with at most 1 MiB per save document.
- 20,000 archive entries, 8 MiB index, 512 MiB data; compile also bounds total
  logical source bytes before deduplication. Author directory tree traversal
  has a 32-level depth and a 24,096-entry visit bound.
- A dedicated stable private root is required and external same-account
  modifications/races are not a supported concurrent writer. File-system
  checks reject static symlinks, hardlinks, non-regular files, reparse points,
  unexpected path components, network paths on Windows and invalid digests;
  the cache implementation is not a handle-pinned race-resistant sandbox.
  The more restrictive Windows approved-vault implementation is a different
  component. Native manager roots are not exposed to mods by any script API.
- No total disk quota, automatic garbage collection, signed publisher authentication, general third-party archive extraction or production OS sandbox yet. Named loadouts, explicit removal, reviewed cleanup, GitHub download and the desktop prototype are implemented; see the separate frontend guide. Keep the root private and use
  trusted test content until platform and security reviews are completed.
  The Python reference desktop remains separate.

## Persistent session protocol (trusted UI only)

Launch `dating_manager LIBRARY session`. Send one UTF-8 JSON object per line
(up to 64 KiB) and receive one JSON response per line. Each response has
`ok` and either `data` or a generic `error`; detailed rejection is in debug logs.
Only the trusted UI may use this protocol; no mod has access to process pipes.

- `{"op":"open"}`: load active pinned profile; optionally supply a player-approved
  `vault_folder`. Restore with `slot`, `digest` and (if required) fresh folder consent.
- `{"op":"command","command":{"op":"wait","minutes":1}}`: execute one engine action
  transactionally, retaining the resulting state. Failed commands do not commit.
- `{"op":"view"}`: inspect the current view, journal length and vault status.
- `{"op":"save","slot":"my_save"}`: explicitly persist the v2 game journal.
- `{"op":"flush"}`: explicitly write staged shared vault data, using expected disk state.
- `{"op":"close"}`: exit without automatic save or flush.

Session actions are logged without raw payloads or vault data. Game state is
in-memory between calls; save replay remains bounded and compatible. The
trust boundary is the fixed host executable and its parent UI, not a local
authentication service. Do not expose the pipe or host commands to mods.

`asset-source PROFILE_SHA ENTRY` provides an encoded data-only PNG/WAV blob to
the trusted UI. Decoding is performed by a distinct bounded executable, not
by the gameplay session.

## Non-publishing profile preview

`dating_manager LIBRARY preview` accepts JSON
`{"roots":{"sample.guest":"*"},"start":"sample.people.harbor","seed":0}`.
Only roots are required. It resolves installed versions, validates package
hashes/manifest identity, compiles a private temporary pack, validates world,
life, scripts and referenced assets, and lists starting scenario IDs/names,
dependency edges, record counts and selected package digests. Supplying
start also checks actual scenario initialization (placement and player view).
It does not activate, publish a compiled profile, or change save slots.
A failed report has ok=false, phase, error and optional bounded dependency
hints for missing identities/versions. Hints consider installed candidates,
including unrelated versions, and are not a solver conflict proof. The
normal activation path validates again; a preview is not an activation token.


## Explicit save compatibility migration

Activate the desired updated mod profile before reviewing the saved game.
`migration-preview SLOT` verifies the original pinned v2 journal, initializes
the target profile using the original start and seed, and replays every
command. It returns ok, source/target digests, command count, changed snapshot
field names, and a review token; failures identify the phase and one-based
replay command index. This is a compatibility check, not a promise of identical
story outcomes. Replayed save history and quests follow the new definitions.

`migrate-save SLOT NEW_SLOT` accepts JSON input `{"token":"<review token>"}`.
It recomputes the preview, requires the exact token, and publishes a verified
copy to a **new** slot. Existing source and destination slots are not
overwritten. A changed source, target or output requires another review.
The old profile remains usable via the original save. Vault-bearing saves,
older save formats, renamed/missing start IDs and incompatible replay commands
are not automatically repaired. No external vault access occurs.


## Campaign checkpoints (trusted live session API)

The trusted host may include `campaign` (1–24 lowercase letters, digits,
or hyphen) and boolean `autosave` with session open. There is no new save
schema: campaign slots are normal named v2 saves. A previously used campaign
must be restored from one of its slots. Autosave rotates three slots at ten
successful commands per checkpoint; failed autosave logs an error without
losing the accepted live game command. The `quicksave` request writes
campaign_<id>_quick. The `rollback` operation accepts keep (earlier command
count), expected_count (the reviewed current count), and backup (fresh
slot name). It checks the pinned profile, replays the requested prefix, and
publishes the prior complete journal to the new backup before switching the
live game. Existing slots cannot be overwritten by rollback. Vault-bearing
games cannot roll back. Neither mods nor panel scripts can invoke these
trusted-host operations.
