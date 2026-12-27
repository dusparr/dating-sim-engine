# Local prototype verification

Source-only development, no GitHub Actions, runners or uploaded artifacts.

The 29 existing Python tests were fetched from the previous main commit and passed in a local scratch checkout. After integrating the world runtime, the complete fetched Python suite passed 44 tests. This includes cross-mod tag/placement chains, permissions, event budget rollback, timed tags, dialogue cursor preservation, capacity, busy participant behavior, include cycle/path safety, and identical world event traces when loading loose definitions or the packed profile. The four world example JSON documents also passed Draft 2020-12 schema validation using local references.

Commands: `PYTHONDONTWRITEBYTECODE=1 python -m unittest discover -s tests -v`, `PYTHONDONTWRITEBYTECODE=1 python -m tools.world_demo`. Temporary binary fixtures generated within tests are discarded. C++ build, live GitHub provider requests and production security/performance remain unverified.

## Life prototype and Safe Script batch

Ran the full fetched local Python regression suite: 74 tests passed, including 15 life-session tests, 15 Safe Script tests, and the existing 44 tests. Coverage includes directed relationships and derived tags, scheduling, timed travel, appointment eligibility and completion, atomic local activation, save replay, packed dialogue loops and script persistence, condition-based loop exit, script-driven world rules, state ownership, forbidden syntax, loop/function/range/value limits, and transaction rollback. Twelve world/life example JSON documents passed Draft 2020-12 schema validation with local references. The headless demo completed the booked coffee date at absolute minute 780, affection 15, money 25. The Tkinter CLI help launches; desktop rendering was not exercised in the headless test environment, and the bundled reference uses text/color placeholders, not artwork. No Actions, runners, uploaded artifacts or live remote download tests. Production parser security, OS isolation, C++/Godot integration and performance remain unverified.

## Life capability extension

Local complete regression suite: **92 tests passed** (74 existing + 18 new). New coverage includes typed stat/relationship mutation and rollback, dependency-checked pure exports, provider purity, shared fuel, inventory bounds and transfer atomicity, item-based requirements/effects, packed reference minigame, deterministic random replay across save, timeout/quit, interrupted game resume, and rejection of undeclared package dependencies. Thirteen example world/life documents validated against local JSON Schemas. The packed ring-toss reference was exercised headlessly: three steady throws -> score 6, result win, one festival token, directed affection 3, energy 95; gifting the token transferred it to the partner and raised affection to 5. Original coffee-date demo still completes at minute 780 with affection 15 and money 25. Tkinter CLI help still starts; visual rendering of the desktop remains unverified in this headless environment. No runners, Actions or artifact uploads. This is a Python prototype, not a hardened OS sandbox or native runtime.

## Uniform permissions and authorized data vault

Ran the full local suite: **110 tests passed** (92 previous, one additional shared-state test, 17 vault-focused tests). Replaced two previous cross-author rejection tests with shared-write behavior, while preserving standalone strict-mode tests and reserved namespace denial. Coverage includes cross-mod typed effects and world rules, third-character writes, disabled storage, explicit session grant, staged/atomic writes, replay without disk I/O, authorization on load, stale/type-sensitive snapshots, path traversal, symlinks/hardlinks, directory replacement, quotas, rollback, and optional packed reference persistence. The packed minigame demo still reports win, score 6, one earned token, successful gift transfer and affection 5. Tkinter CLI help starts; desktop rendering and Windows-specific filesystem fallback remain unverified. No runners, Actions or uploaded artifacts. Version 2 saves intentionally do not migrate version 1; no production OS sandbox/audit.

## Native C++20 foundation

Built the native core, inspector and both C++ test programs locally with GCC 14.2.0, C++20, strict warnings treated as errors and undefined-behavior sanitizer. The final run of `PYTHONDONTWRITEBYTECODE=1 python -m tools.native_check --sanitize` passed **71 native assertions**, the existing discovery-cycle test, **66 Python/native schedule and content-count parity snapshots** (33 bundled reference, 33 extended cross-mod school/eligibility fixtures), and **14 malformed/corrupt package rejection cases**. Native tests also cover busy participants and location capacity, multi-source tag expiry, grouped predicates, transactional integer state, manifest constraints and cyclic JSON includes. All **110 Python regression tests passed** unchanged. The cross-language fixture pipeline creates local packs temporarily and verifies native reads; no network access, runners, Actions or artifact uploads.

CMake configuration was supplied but the CMake executable was unavailable in the local test environment; the actual build used the documented direct compiler driver. No native SQLite, Safe Script VM, full game activation, vault, presentation/asset decoding, performance benchmark, Windows build, fuzz campaign or production security audit was performed. See [native migration](../native-port.md) for the exact implemented boundary and remaining work.

## Native gameplay, Safe Script, events, save/replay and approved vault

Final local run: `PYTHONDONTWRITEBYTECODE=1 python -m tools.native_check --sanitize` with GCC 14.2.0, C++20, strict warnings treated as errors and UBSan. Results:

- **72 native foundation assertions** and the original native discovery-cycle test passed.
- **100 native gameplay assertions** passed, including 512 deterministic source-mutation smoke inputs; static/runtime rejection, dialogue branches and loops, script fuel and function depth, event cascades, interruption/resume, typed state, cross-character and cross-mod write policy, minigame completion rollback, direct-export dependency denial, denied and approved vault operations, stale snapshots, symlinks/hardlinks, approved directory replacement and native save replay authorization.
- **52 script Python/native result comparisons**, **32 paired rejected scripts**, and **3 pure export comparisons** passed.
- **10 packed gameplay command replays** matched **61 per-command Python/native snapshots** (typed state, directed relationships, items, positions, session/cursor/minigame state and event traces). These include the booked coffee date, looping conversations, minigame rewards and gift transfer, seeded random throws, quit/timeout, weekly scheduling and a separately packaged angry-character cross-mod interruption followed by resumption.
- **20 bidirectional version-2 save restores** passed (ten in each direction), with matching canonical save document and package/content fingerprint. Three tampered or unauthorized restore cases were rejected. Native authorized vault-save replay was tested in C++.
- The native POSIX vault read a Python-written file; game commands staged changes without disk I/O, and the trusted host flushed them explicitly. Python read back the resulting file successfully.
- **66 native/Python scheduling/profile comparison snapshots** and **14 malformed/corrupt package rejection cases** still passed.
- All **110 existing Python regression tests** passed unchanged.

Native `dating_replay` ran the actual bundled reference gameplay against compiled packs, not a mock. The source tests used only temporary local directories and files, and did not use runners, GitHub Actions, remote provider access, artifact uploads or binary releases. CMake and SQLite development headers were unavailable in the local environment; the build used the direct compiler driver. No native installed-mod/registry SQLite migration, provider download integration, production visual UI or Windows vault file backend/build has been performed. The bounded parser accepts the portable grammar described in [native migration](../native-port.md), not every spelling accepted by Python's AST parser. UBSan, mutation smoke testing and golden traces do not establish production memory safety, complete language parity, platform security or performance. Production isolation, more extensive fuzzing, resource limits and asset-decoder review remain required.

## Windows-first native vault implementation

Local verification of the Windows path-policy parser and Linux native regression suite: GCC 14.2.0, C++20, strict warnings as errors and UBSan. Ran the complete driver `python -m tools.native_check --sanitize` and the Python unit suite. Results: **97 core assertions** (including 25 new Windows path-policy checks), **102 gameplay assertions** (including new hardlink write rejection and unchanged original data), discovery-cycle test, **110 Python tests**, **52 script parity cases**, **32 paired rejection cases**, **3 pure exports**, **10 gameplay replays / 61 matched snapshots**, **20 bidirectional v2 saves / 3 rejected tampered or unauthorized saves**, **66 schedule/content snapshots**, **14 malformed/corrupt packages**, and POSIX/Python vault interoperability all passed.

Windows 10/11 backend, Unicode native CLI arguments, conditional Windows junction/symlink/hardlink/replacement/malformed-target tests, CMake integration and the local PowerShell runner have been added. The Windows path grammar tests ran on Linux; Windows API calls and Windows-only fixtures were not exercised because this environment has no Windows SDK, MSVC or Windows runtime. CMake and the PowerShell wrapper also remain unexecuted here. Verify on a real Windows system before enabling the native backend for production use. No CI runners, Actions, releases or artifacts were used. The Python desktop is not yet bound to this native vault.

## Native SQLite manager and pack compiler

Native local manager integration is covered by tools/native_manager_check.py,
invoked by the same complete native_check driver. The test runs real SQLite
queries across separate CLI processes, checks version and reverse-dependency
queries, cycle-safe dependency resolution, engine compatibility, conflicts,
idempotent installs, ambiguous identity denial, corrupt/missing source and
compiled blobs, transactional activation/refresh rollback, semantic activation
failures, compiled-profile reuse/regeneration, orphan import, Python cache
migration, stored schema version, Unicode host paths, and unsafe source
file rejection. It compares native-created mod packages and the compiled
reference profile byte-for-byte against Python outputs, and verifies a
1,001-entry author pack with only two unique payload blobs. Initial and seeded
native-created gameplay snapshots match Python.

The local environment has the actual SQLite 3.46.1 shared library but lacks the
SQLite development headers and CMake. For this run, a temporary declaration-only
header matching the subset of the documented SQLite C interface was provided
through --sqlite-include, and the actual installed library was linked using
--sqlite-library. No shim implementation, SQLite binary or development header
was committed. The normal Windows/Linux build requires the official SQLite
development package. This validates the real runtime and the C++ calling code
locally, not compilation against the official SDK or Windows runtime behavior.

Final local run with GCC 14.2.0/C++20, strict warnings as errors and UBSan:
**105 native manager integration assertions**, **97 core assertions**, **102
gameplay assertions**, discovery test, **110 Python unit tests**, 52 script
parity comparisons, 32 paired script rejections, 3 pure exports, 10 gameplay
replays/61 matching snapshots, 20 bidirectional saves/3 invalid-save
rejections, 66 scheduling/content snapshots, 14 malformed package rejections
and Python/POSIX vault interoperability all passed. The local fixture pipeline
does not run GitHub Actions or contact remote providers. The Windows-specific
runtime, CMake configuration and PowerShell wrapper remain unexecuted here.

## Managed native save slots

Database schema 2 adds named save slots pointing to the exact SHA-256 of the v2
journal and compiled profile. The schema-1-to-2 migration preserves installed
metadata and the active profile. The final local UBSan run passed **153 native
manager integration assertions** (including managed save import/export,
byte-identical Python save bytes, deduplicated immutable payload, slot overwrite
rollback, restoration after switching to a different compiled profile,
corrupted save/profile rejection, and schema migration). It additionally passed
**11 native authorized-save-host assertions** exercising the approved vault with
an actual game/minigame, a host-created authorized slot, refusal without a fresh
grant, explicit authorized in-memory restoration, refusal of unauthorized import
and no implicit external vault writes.

All 97 core assertions, 102 gameplay assertions, 110 Python unit tests, original
discovery test, script/game/save/scheduling parity and malformed-package
rejections passed. The same native test pipeline ran successfully in
--build-dir mode against the locally built Linux executables with SQLite 3.46.1
and UBSan. This exercises the prebuilt-executable driver but not MSVC, CMake or
the Windows filesystem APIs. As in the preceding local manager run, the
temporary SQLite C ABI declaration header was only for local testing; normal
builds require the official development headers. No artifacts, runners or
Actions were used.

The tests exposed an existing distinction between the manifest ID grammar and
playable owner namespaces: a hyphenated manifest identity may install but
cannot be activated in either gameplay runtime. The regression verifies the
native manager preserves the current profile when this occurs; the portable
authoring guidance now lists the intersection of the two grammars. The
underlying grammar mismatch has not been changed in this increment.

## Native registry, named loadouts, diagnostics and Godot bridge

The local GCC/C++20 strict-warning UBSan run passed 97 core, 102 gameplay,
161 native manager integration, 11 authorized save host and 30 injected
GitHub registry/download/loadout/cleanup assertions. The discovery test,
52 script parity comparisons, 32 paired rejections, 3 pure exports,
10 gameplay replays/61 complete matching snapshots, 20 bidirectional v2 saves,
3 invalid-save rejections, 66 original/extended cross-mod schedule snapshots,
14 malformed/corrupt package rejections and Python/POSIX vault interoperability
also passed. A separate local run passed all 110 Python unit tests.

Godot 4.8 headless opening-screen smoke and native install/activation/dialogue/
save/restore integration smoke passed. The first integration run caught a
trusted frontend path containing parent traversal; the native manager rejected
it and wrote an error log. Normalizing the trusted example path fixed the
problem, and the complete test suite passed on rerun. The native CLI tests
confirmed successful and failed operations appear in the structured logs with
timestamps and durations.

The registry tests use injected responses rather than real HTTP traffic or
provider accounts. Actual Windows builds, desktop interaction, live download,
decoder isolation and direct Nexus/LoversLab authenticated downloads remain
unverified or pending as described in the frontend guide. The Linux test
machine used its installed SQLite 3.46.1 runtime with a temporary local C ABI
declaration header; normal builds require the official development headers.
No runners, Actions, hosted artifact or binary uploads were used.

## Persistent sessions, vault grants and bounded asset worker

The local strict-warning GCC/C++20 UBSan run passed the prior 401 native
assertions (97 core, 102 gameplay, 161 manager, 11 authorized save host, 30
registry), and **196 additional live session, vault, decoder and mutation
assertions**. These include a pinned profile, rollback after rejected commands,
named save/restore, fresh vault grant, staged changes with no implicit disk
write, explicit flush, stale external-data refusal, synthetic PNG/WAV source
lookup, precise RGBA8/PCM16 decoding, malformed payload rejection and 32
deterministic PNG bit mutations.

A 100-command live-session benchmark on the small reference scenario took
0.016 seconds (0.16 ms/action), including JSON pipe round trips, not startup,
asset decode or save replay. This is not a large-library or Windows benchmark.

Godot 4.8 headless opening-screen and persistent native dialogue/save/restore
smokes passed (same host PID for all three dialogue actions). The previous
script/game/save/schedule parity, 14 malformed package rejections, and
POSIX vault interoperability passed. A separate local run passed all 110
Python tests. As before, the Linux system SQLite runtime was used with
temporary local C ABI declarations because its development header was
unavailable; normal builds require official headers. No Actions, runners,
artifacts or binaries were published.

The synthetic PNG/WAV files are generated by the test, not included in mod
packages or published. The native worker's byte decode and host asset lookup
were tested; actual Godot textured audiovisual desktop rendering, Windows
Job Object/vault behavior and the Windows CMake/MSVC build remain unverified.
Process separation and resource limits are not a full OS sandbox. Keep
untrusted decoding disabled until stronger isolation and security review.

## Playable alpha, profile preview and mod-author tooling

A strict GCC/C++20 UBSan integration run passed the previous 597 native
assertions, discovery, script/game/save/schedule parity, malformed package
rejection and vault interoperability. The expanded Godot headless dialogue
and save/restore smoke also passed. The new targeted alpha run used a separate
strict GCC C++20 -O0 native host build and passed **133 assertions**: isolated
author validation and missing dependency hints; non-publishing profile preview
and scenario selection; four independently packed modules; cross-mod SCHOOL
and CAFE scheduling, independently supplied generic/character-specific
activities, dialogue loop, directed relationship values, appointment and
calendar display, cross-mod save restoration, and 100 selected data packages.
The 100-package synthetic fixture (16 extra scheduled characters, no large
media) took 1.208 s for 96 individual imports and 0.104 s for semantic preview.
This is a local small-data benchmark, not a large-media or Windows performance
guarantee.

A final separate Godot 4.8 headless run exercised preview, four-mod dialogue,
contact presentation, saving and restoring in the persistent session. All
110 Python unit tests and a separate complete original Mira guest date passed.
The expanded alpha check is included in future native_check runs and can be
run independently using tools.native_alpha_check with a built native host.
The original demo JSON files and new guest package were published verbatim
in the public test registry (commit 92935f41853fdd12cabf48e6cae9baf0ca65345f);
catalog and all 15 mod files were verified via GitHub connector. Runtime
live HTTPS retrieval was not exercised here. Actual Windows build, launcher,
desktop visuals and fully isolated untrusted decoding remain manual/future
verification tasks. Local SQLite testing used temporary ABI declarations
as before. No runners, Actions, binary releases or artifacts.

## Integrated systems and local optimized regression

The local Linux direct-compiler build used C++20, GCC 14 strict
`-Wall -Wextra -Wpedantic -Werror -g -O1`, the locally available SQLite3
header/runtime, OpenSSL, curl and zlib, and Godot 4.8 headless. No runners,
remote downloads, binary uploads or artifacts were used.

- 110 existing Python unit tests passed.
- Complete native suite passed: 97 core assertions, 102 gameplay assertions,
  161 manager assertions, 11 authorized-save host assertions, 30 registry
  assertions, 196 session/vault/decoder/mutation assertions, 133 alpha
  assertions and 49 authoring checks.
- 136 new systems checks passed in the optimized suite, including panel
  validation and native/Python parity, NPC relationship seeds and tags,
  time/conversation encounters, interruption and resume, campaign collision
  rejection, rotating autosaves, quicksave, rollback backup, and denial of
  vault-enabled rollback. The subsequent targeted graph-editor guided
  relationship-effect check brought this suite to 137 checks.
- 52 script parity cases, 32 paired rejection cases, 3 pure export tests,
  10 full gameplay replays (61 complete matched snapshots), 20 bidirectional
  v2 restores, 3 tampered/unauthorized save rejections, 66 scheduling/profile
  parity snapshots and 14 malformed packs passed. The previous binary's
  actual v2 save restored with an identical state in the new host.
- Both Godot gameplay smoke tests passed, including a live mod-defined integer
  input, control button and named quicksave, and the decoded cache smoke
  passed separately. 100 selected packages validated in the full suite
  (0.026 seconds semantic preview in this run); 100 native live-session
  actions with JSON IPC took 0.019 seconds. These are local fixture results,
  not end-user performance guarantees.

The first optimized build raised a GCC variant-temporary warning in tag
diagnostics, which was resolved without disabling strict warnings. Full
regression then passed. Windows/CMake execution, Windows batch execution,
and the visual Tkinter editor on a graphical desktop remain unverified.
The graph editor document-model tests ran headlessly. The full native target
is not claimed to be a fully hardened OS sandbox.
