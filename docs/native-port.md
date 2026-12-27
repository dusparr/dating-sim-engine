# Native C++20 migration

The C++20 engine is now a headless gameplay candidate, running existing packed content without embedding Python. The Python engine remains the reference, alternative authoring toolchain and desktop presentation; the native host now also manages local mod libraries and compiles profiles; both gameplay cores use the version-2 deterministic save journal. No mod DLLs, executables, plugins, generic FFI or OS calls are supported.

## Build and verify locally

Windows 10/11 is the primary deployment target; Linux remains a development/test target. The native Windows vault backend has been implemented, but has not been compiled or run on Windows yet.

Requirements: C++20 compiler, OpenSSL development library (libcrypto), SQLite3 development library (3.35+), libcurl development library, zlib development library (1.2.9+), Python 3 for parity fixtures; CMake 3.20+ for the normal build.

```sh
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

On Windows, from Developer PowerShell for Visual Studio, with locally installed compatible OpenSSL, SQLite3, libcurl and zlib development packages:

```powershell
.\tools\native_check.ps1 -OpenSSLRoot "C:\path\to\openssl" -SQLiteRoot "C:\path\to\sqlite" -CurlRoot "C:\path\to\curl" -ZlibRoot "C:\path\to\zlib"
```

If a local vcpkg toolchain and matching OpenSSL, SQLite3, libcurl and zlib packages are already installed, pass the toolchain instead:

```powershell
.\tools\native_check.ps1 -ToolchainFile "C:\vcpkg\scripts\buildsystems\vcpkg.cmake"
```

The script builds the native core, runs CTest, then runs the full Python/native fixture pipeline against the built executables. To reuse an existing CMake build:

```powershell
python -m tools.native_check --build-dir build --config Debug
```

Use -TempRoot (script) or --temp-root (Python driver) to choose an existing local NTFS/ReFS directory with no junction/reparse-point ancestors if the default temporary location is redirected. A Windows run must exercise the actual vault file service; directory junction tests are mandatory, while file-symlink creation may be skipped if the OS denies the fixture. Windows manager, inspector, replay and gameplay test CLIs accept Unicode filesystem arguments through wide-character entry points. The native script and replay protocols remain UTF-8 JSON. The script invokes locally installed tools; do not configure a package-manager toolchain that automatically downloads dependencies if offline operation is required.

On Linux the standalone test driver works without CMake and discards all build outputs:

```sh
python -m tools.native_check
python -m tools.native_check --sanitize
```

The latter uses GCC/Clang undefined-behavior sanitizer. It builds the core and CLI with strict warnings, executes native tests and creates temporary profile packs using the Python manager. It compares native scheduling and full gameplay command snapshots with Python, checks script arithmetic/control flow and rejection behavior, verifies vault interoperability on POSIX (and Windows when using the CMake build driver), and rejects malformed containers. It also exercises the native SQLite mod manager, pack compiler, activation/cache reuse and failure rollback. The direct compiler mode accepts --sqlite-include and --sqlite-library for a locally installed development header/library in a nonstandard location. It does not contact providers, launch runners or upload artifacts.

Inspect a profile compiled by the existing Python toolchain:

```sh
./build/dating_inspect /path/to/profile.dspack 480 0
./build/dating_inspect --verify /path/to/mod.dsmod
```

The optional integers are absolute game minute and seed. The first command outputs mod versions, life group counts, entity counts and one deterministic ambient scheduling snapshot. The second validates container integrity only, not gameplay semantics or compatibility.

Replay an explicit command sequence in the native gameplay engine:

```sh
./build/dating_replay /path/to/profile.dspack sample.people.harbor 0 < commands.json
```

Example commands.json for the bundled reference:

```json
[
  {"op":"travel","route":"sample.town.station_campus"},
  {"op":"start","activity":"sample.social.chat","partner":"sample.people.alma"},
  {"op":"choose","choice":"kind"},
  {"op":"choose","choice":"back"},
  {"op":"choose","choice":"kind"},
  {"op":"choose","choice":"leave"}
]
```

The CLI emits newline-delimited JSON snapshots: initial state and one snapshot per successful command. It validates the pack, life records, world rules, referenced assets, script grammar and command fields. It does not download content, draw graphics or grant storage. The CLI also supports explicit save output and restore from stdin, never automatic file writes:

```sh
./build/dating_replay /path/to/profile.dspack sample.people.harbor 0 --save < commands.json > save.json
./build/dating_replay /path/to/profile.dspack --restore < save.json
```

The restore command denies saves with vault data; only a trusted host that has separately obtained player authorization may replay those. The reference player can return to earlier dialogue nodes, book dates, move between locations, stop minigames, or transfer gifts. The native session journal is bounded to 1,024 commands.

## Native modules

| Module | Current responsibility |
|---|---|
| `dating/json.hpp` | Strict integer-only JSON, duplicate-key rejection, UTF-8 and surrogate validation, bounded document size/depth/nodes |
| `dating/package.hpp` | Verified read/stream operations for DSPACK01, checked offsets and names, streamed SHA-256 verification, deduplicated blob checks, no extraction |
| `dating/content.hpp` | Mod identity/version/constraint parsing, bounded dependency solver, lock checking, mod-relative JSON includes, aggregate profile budgets |
| `dating/tags.hpp` | Indexed all/any/exclude selectors, source grants and expiration |
| `dating/world.hpp` | Location/character validation, cross-mod ambient scheduling, namespace resolution, tag/state predicates and integer actions |
| `dating/script.hpp` | Native lexer/parser/validator and immutable bounded scalar/flat collections, functions, loops, fuel, pure exports, explicit host capabilities |
| `dating/runtime.hpp` | Dialogue choice validation, loops and conditional destinations; bounded reactive events with priority, tag cascades, action records, activity interruption, suspension and resumption |
| `dating/life.hpp` | Typed life schema, declarative effects, directed relationship tags, inventory, session state, travel, appointments, minigames, pure dependency-checked exports, atomic command journal and compatible version-2 save serialization/replay |
| `dating/vault.hpp` | Opt-in staged data snapshot; on POSIX and Windows a separate trusted-host reader/writer for a fixed JSON file within the approved directory |
| `dating/manager.hpp` | Trusted local host: SQLite manifest/reverse-dependency index, content-addressed install and refresh, streamed packing, transactional compiled profile activation and content-addressed managed save slots |
| `discovery.hpp` | Existing bounded cycle-safe catalog traversal skeleton |

The native loader consumes existing .dsmod and .dspack containers. Both native and Python paths create and install packs. The native host now supports commit-pinned GitHub registry discovery/download and a Godot desktop frontend; the reference Python desktop remains available. See [native mod library](native-manager.md) for native commands, migration, limits and trust assumptions. Native and Python can use the existing version-2 journal format for shared-write profiles with matching content, seed, manifest dependencies and full-package fingerprint. Mod authors do not need a new format or C++ compiler. The native loader rejects non-integer JSON numbers and malformed Unicode, sets a cumulative 64 MiB world/life document read budget, and applies a 128-mod profile limit.

## Script portability

Native Safe Script recognizes the documented core constructs and uses the same named builtins, including pure exports, game-context calls and the life/vault API. It is parsed by a C++ lexer and recursive-descent parser, **not** a general Python parser or CPython. The portable syntax uses space indentation, decimal integer literals, single/double quoted strings with supported escapes, parentheses/brackets for multiline expressions, and one simple statement per logical line. No adjacent/triple/raw string literals, numeric separators or alternate bases, semicolon, backslash line continuation, tabs in indentation, unsupported Unicode escapes, tuple/attribute syntax, or arbitrary Python syntax. The native parser counts its own syntax nodes and recursion; effective syntax limits can be stricter than Python's AST limits, notably for deeply nested expressions. Both implementations use 16 KiB source, a 1,024-node syntax budget, maximum syntax depth 32, 8,192 fuel units, 16 active calls, 64 locals and flat bounded values. Runtime fuel is logical work accounting, not a precise CPU/time measure. Use both tests for portable mods; do not treat permissive Python-only spelling as a native feature.

All static source is validated, including functions and unreachable branches. Runtime dispatch allows only the explicitly named builtins and a fixed list of Life capabilities; no generic dynamic invocation, host objects, native plugin loading or script-driven processes. Pure exports run with no host capabilities, share caller fuel, and require a direct manifest dependency when crossing mod owners.

## Trust boundaries and remaining limitations

The host, not a mod, chooses the local pack path. SHA-256 validates consistency with the indexed hash; it is not publisher authentication. A compiled lock records original mod hashes, but an independently supplied profile is not proven to originate from those packages just by inspection. Only pass stable files in the engine-managed cache to the reader. The native manager now stages and hashes inputs, verifies active profile bytes, rejects static filesystem redirects and commits active metadata transactionally in SQLite. It requires a stable private cache; it does not authenticate remote origins or guarantee protection from unrelated same-account filesystem races. Direct reader APIs still require a trusted stable path. It does not decode images/audio.

The native gameplay candidate validates and executes the shared-write playable Game policy, not the Python standalone strict-owner World or legacy EventRegistry modes. All enabled mods can change validated game state, but cannot mutate arbitrary host state. Unknown and reserved integer namespaces are not writable. Derived relationship tag updates use source grants, and tag cascades and interruptions are bounded. A command stages the entire game state and commits only on success. Native save/restore serializes the version-2 journal as bounded JSON, computes the same canonical content fingerprint using the actual opened package's SHA-256, checks the fingerprint before replay, and validates every command. The trusted native manager provides named save slots bound to their exact compiled profile and validates/replays save bytes before atomically publishing slot metadata. A direct replay caller is responsible for its own trusted output path; there is no automatic mod-facing file write. This is compatibility/integrity checking, not a cryptographic signature for an untrusted save. Native restores that require vault data need explicit authorization and replay from the saved initial snapshot without disk writes. The production presentation remains unfinished.

The native vault accepts an explicitly approved initial snapshot through a trusted host method before the first command. The script VM cannot authorize itself, access any path or flush a file. Successful commands stage shared data; a separate trusted host must explicitly flush via DataVault::write with its expected previous snapshot. The POSIX file service pins the approved directory and checks its identity, denies symlink/hardlink/special-file targets, uses bounded JSON and atomic replacement, and detects stale expected snapshots. The Windows backend accepts a dedicated existing absolute folder on a local NTFS/ReFS drive only. It rejects UNC, device, drive-relative, traversal, alternate-stream and ambiguous paths, substituted folder roots and reparse-point ancestors (including junctions), then opens each directory component using a pinned parent handle without following reparse points. It checks volume and 128-bit file identities, denies special and hard-linked data files, limits reads, and writes a flushed random staging file with handle-relative replacement. Unsupported or inaccessible paths fail closed. See the Microsoft API references for [NtCreateFile](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nf-wdm-ntcreatefile), [FILE_ID_INFO](https://learn.microsoft.com/en-us/windows/win32/api/winbase/ns-winbase-file_id_info) and [FILE_RENAME_INFO](https://learn.microsoft.com/en-us/windows/win32/api/winbase/ns-winbase-file_rename_info). The Godot desktop now exposes a one-session grant and explicit flush UI using this native backend. The Python desktop retains its own reference file service. These checks are not a cross-process locking protocol, comprehensive power-loss durability guarantee or proof against local filesystem races. Keep a dedicated mod-data folder. Windows-native compilation and runtime verification are pending.

The native parser and VM are new implementations, not audited security boundaries. Sanitizer tests, deterministic mutation smoke tests and parity cases are evidence, not comprehensive proof of memory safety or exact compatibility. Production needs process isolation, resource/time limits, fuzzing, reviewed parsers and asset-decoder limits before treating untrusted downloaded content as safe.

## Current desktop and remote-source increment

See [native frontend and remote sources](native-frontend.md) for the opening
mod-library screen, native gameplay bridge, account-mediated provider handoffs,
named exact loadouts, cache maintenance, debug logs and manual test checklist.
The Godot UI uses a trusted native host executable and passes bounded JSON
requests; mods never supply Godot scripts or resources. The headless native host
remains independently usable.

## Next migration increments

1. Run real Windows builds and public GitHub transport tests; review provider API
   integrations and account consent. Nexus/LoversLab currently use browser-authorized import.
2. Validate the persistent session and folder-authorization controls in Windows.
3. Add OS-level filesystem/network isolation and independent decoder review before enabling downloaded artwork by default.
4. Expand performance profiling, fuzzing and security review; verify the UI on
   actual Windows desktop hardware.

No runners, Actions workflows, binary releases or uploaded artifacts are added.
