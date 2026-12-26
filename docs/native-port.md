# Native C++20 migration

The Python engine remains the runnable reference and authoring toolchain. The native core is a parallel, source-compatible-with-existing-content implementation, not yet the gameplay executable. There are no mod-provided DLLs, executables, native plugins, embedded Python interpreters or arbitrary OS calls.

## Build and verify locally

Requirements: C++20 compiler, OpenSSL development library (libcrypto), Python 3 for parity fixtures; CMake 3.20+ for the normal build.

```sh
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

On Linux the standalone test driver works without CMake and discards all build outputs:

```sh
python -m tools.native_check
python -m tools.native_check --sanitize
```

The latter uses GCC/Clang undefined-behavior sanitizer. It builds the core and CLI with warnings enabled, executes native tests, creates temporary profile packs using the Python manager, compares native scheduling and content counts across seeds and times, and rejects malformed containers. It does not contact providers, launch runners or upload artifacts.

Inspect a profile compiled by the existing Python toolchain:

```sh
./build/dating_inspect /path/to/profile.dspack 480 0
./build/dating_inspect --verify /path/to/mod.dsmod
```

The optional integers are absolute game minute and seed. The first command outputs mod versions, life group counts, entity counts and one deterministic ambient scheduling snapshot (no active conversations or previous placements). The second validates container integrity only, not the semantics or compatibility of its contents.

## Native modules

| Module | Current responsibility |
|---|---|
| `dating/json.hpp` | Strict integer-only JSON, duplicate-key rejection, UTF-8 and surrogate validation, bounded document size/depth/nodes |
| `dating/package.hpp` | Read-only DSPACK01, checked offsets and names, streamed SHA-256 verification, deduplicated blob checks, no extraction |
| `dating/content.hpp` | Mod identity/version/constraint parsing, bounded dependency solver, lock checking, mod-relative JSON includes, aggregate profile budgets |
| `dating/tags.hpp` | Indexed all/any/exclude selectors, source grants and expiration |
| `dating/world.hpp` | Location/character validation, cross-mod tag-based ambient scheduling, namespace resolution, bounded tag/state predicates and transactional integer actions |
| `discovery.hpp` | Existing bounded cycle-safe catalog traversal skeleton |

The native loader consumes existing `.dsmod` and `.dspack` containers. Python still creates and installs packs, resolves registry sources, runs gameplay and enforces storage authorization. Mod authors do not need a new format or a C++ compiler. The native loader intentionally rejects non-integer JSON numbers and malformed Unicode, sets a cumulative 64 MiB world/life document read budget, and applies a 128-mod profile limit. These are stricter in some cases than the prototype; changes must be documented and tested before native activation replaces Python activation.

## Trust boundaries

The host, not a mod, chooses the local pack path. SHA-256 validates consistency with the indexed hash; it is not publisher authentication. A compiled lock records the original mod hashes, but an independently supplied profile is not proven to originate from those packages just by inspection. Only pass stable files in the engine-managed cache to the reader. The native reader does not yet implement the Python manager's staging, active-pointer hashing, trusted-origin checks or OS filesystem protections. It does not decode images/audio.

World and life records are read; the full script, rule, dialogue and life schemas are **not** validated or executed by this native slice. It must not be used as an activation security gate. Integer actions are a small legacy subset; the host must provide an authorization policy for actual game writes, and this API is not exposed to mod scripts. Native memory safety is not established by unit tests or UBSan alone; fuzzing, reviewed parsers, OS isolation, asset-decoder limits and resource accounting are required for production.

The intended runtime capability model is unchanged: every enabled mod receives the same validated game-state API; no arbitrary filesystem/network/OS operations. Shared persistent mod storage will be mediated by a host-controlled vault with explicit player approval and bounded read/write operations. Native vault calls are not implemented yet.

## Next migration increments

1. Port the typed state/life validator and runtime capabilities, including tags, event transactions and rollback.
2. Port the Python-shaped Safe Script parser/validator and interpreter to a closed native value model with fuel, stack, memory and collection budgets. Match Python traces for loops, functions and malicious scripts. No dynamic native loading.
3. Port dialogue, relationships, schedules with live state, travel, appointments, inventory, minigames and save/replay.
4. Move the installed/registry SQLite index, pack compiler, staging, lock/profile activation and approved storage vault into native host services. Keep the existing Python pack/build tooling usable.
5. Bind the native core to the production visual-novel presentation layer; only expose bounded engine capabilities to content.
6. Evaluate profiling, fuzzing and Windows/Linux native builds. Keep Python golden tests until these gates pass.

No runners, Actions workflows, binary releases or uploaded artifacts are added by this migration.
