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

No command invokes mod code as a native process, downloads files, extracts a
container, opens mod-supplied filesystem paths or executes mod-provided SQL.

## Library layout

```text
native-library/
  manager.sqlite
  packages/
    <package-sha256>.dsmod
  compiled/
    <profile-sha256>.dspack
```

Publish a mod simply by distributing the .dsmod file created by pack-install.
Its name in packages is the SHA-256 of its contents. The directory and contained
files are selected by the trusted host; a mod cannot choose its destination.

- SQLite schema version 1 stores package identities, canonical manifest JSON,
  direct dependency rows keyed by package digest, a reverse-dependency index,
  compiled-profile mappings, and one active profile (digest, scenario start,
  seed). Identity is unique by mod ID and version. Different bytes claiming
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
  its scripting invalid. Activation validates the complete game before
  committing the active slot. SQLite transactions serialize cooperating
  manager writes. A failed resolution, install, compile or activation does
  not publish changed index/active metadata. A crash after a file publish and
  before database commit can leave an unindexed cache blob; refresh can
  recover it. Directory flush is best-effort; this is not a proof of
  crash/power-loss durability or an adversarial filesystem transaction.

## Compatibility and migration

Native and Python use the same package and profile formats. A separate native
library may adopt existing Python-written content-addressed .dsmod files by
copying them into its packages directory and running refresh. Then select and
activate roots in the new host. The Python reference uses active.json, whereas
the native host uses SQLite; they must not concurrently manage the same
directory. Python can open a native-generated .dspack directly; no mod or save
format change is introduced. Saves still use the preexisting v2 journal format;
native host save-file picker and atomic save-file service are separate work.

## Budgets and trust assumptions

- 512 installed package identities and 16 MiB of canonical manifest metadata.
- 128 selected mods; existing bounded dependency solver, including resolution
  across finite dependency cycles. 1,024 cached lock mappings.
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
- No total disk quota, automatic garbage collection, uninstall API, named
  profiles, remote-origin authentication, download service, archive extraction,
  production OS sandbox or GUI integration yet. Keep the root private and use
  trusted test content until platform and security reviews are completed.
  The Python reference desktop and GitHub metadata discovery remain separate.
