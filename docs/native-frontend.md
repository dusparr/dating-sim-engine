# Native desktop, registry and diagnostic workflow

## Windows launch and manual validation

Install local MSVC/CMake, OpenSSL Crypto, SQLite3, libcurl, zlib (1.2.9 or later) and Python. The
optional Godot frontend uses a trusted Godot 4.8 installation. Use patched dependencies and libcurl with working platform CA trust (a
local CA bundle may be required by the selected Windows libcurl build). No
runner, workflow, binary release, or artifact hosting is needed.

From Developer PowerShell in the engine repo:

```powershell
.\tools\native_check.ps1 -ToolchainFile "C:\vcpkg\scripts\buildsystems\vcpkg.cmake" -Godot "C:\Godot\Godot.exe"
C:\Godot\Godot.exe --path presentation -- --manager "$PWD\build\Debug\dating_manager.exe" --library "$env:LOCALAPPDATA\DatingSimEngine\native-library"
```

The toolchain must already be installed with the matching libraries. Alternatively
supply -OpenSSLRoot, -SQLiteRoot, -CurlRoot and -ZlibRoot. Do not configure automatic
dependency downloads if offline operation is required. The UI Settings page
allows a trusted player to select the native executable path and private
library folder. Mods cannot change either. Native code handles the gameplay,
SQLite, pack validation, profile activation and saved journals. Godot passes bounded JSON requests to the fixed native host executable, without invoking a shell. Library/network commands use background workers; a persistent child process retains the active game and a pinned profile. One action per JSON-line request, not a replay per click. Save validation still replays the journal. The game retains the existing 1,024-command journal limit. A disconnected session must be reopened from a saved slot. Close/save before switching profiles, settings or library; simultaneous external library administration is not supported.

The single-script launcher can configure/build the locally installed
dependencies and run Godot: `.\tools\launch_windows.ps1 -Godot "C:\Godot\Godot.exe" -ToolchainFile "C:\vcpkg\scripts\buildsystems\vcpkg.cmake"`. Omit the toolchain if the packages are already discoverable by CMake. Add -Validate to build and test everything locally, -Rebuild to rebuild, or -NoLaunch to stop after the build. No dependency installation is performed.

### What to test manually

1. Install expanded demo; this compiles four independent original example modules locally. The old three-module demo remains available.
   From the opening screen, select installed mods, check the plan, activate
   the sample.people.harbor scenario and travel to campus. Inspect profile first to list validated scenarios and dependency hints. Select Mira in the People and activities filter; see relationship values in both directions.
2. Help Mira with the archive, loop through the dialogue, book her tea date and use the named calendar to arrive on time. Chat with Alma; choose a response, loop back and leave. Test booking an
   appointment, waiting, ring-toss and gifting. The scene uses the native
   engine's labels, choices, status and available commands. It deliberately
   does not load mod-provided scenes or GDScript.
3. Save into a named slot, return to the library, remember the active loadout,
   then activate a different compatible selection. Restore the slot and
   confirm the exact original profile is used.
4. Discover the test registry dusparr/dating-sim-repo-test. It references
   itself and the central registry. Both must be visited at most once per
   pinned repository/commit/path; review the remote selection before download.
   The default central registry is dusparr/dating-sim-github-locations.
5. Open Nexus or LoversLab by a game/mod ID or file ID (respect their
   account requirements). Import a supported data-only .dsmod or trusted
   unpacked mod folder after downloading. Test an invalid package and confirm
   the error does not replace the active profile.
6. Remember a loadout, remove a nonactive version, preview cleanup and confirm.
   The active profile and any profile held by a loadout or save remain
   protected. Forgetting a slot/loadout removes its pointer, not the blob.
7. Test an incorrect path or missing dependency. Open Debug logs from the top
   bar and review both successful and failed operations.

### Session storage and artwork

Settings > Allow data folder grants one next session access to a dedicated
existing directory. Confirm the grant, then open a new game or restore a
vault-bearing save. The grant is consumed, never persisted. Every mod has the
same bounded shared storage API. Only Write mod data (with a second explicit
confirmation) flushes changes; saving the game does not. Revoking access
ends the session. Restore requires the selected vault to match either the
saved initial or replayed final snapshot. External changes after opening
block flush. No raw folder path is exposed to mods.

Settings > Enable bounded PNG and WAV asset decoding is off by default.
The host reads named immutable profile entries, up to 4 MiB each; a separate
trusted dating_decode executable receives only bytes and a format selector.
Godot receives raw RGBA8 or PCM16, validates dimensions and sample lengths,
and constructs the texture or audio stream. No Godot resource files or encoded
image/audio loaders are used by this path. Static noninterlaced 8-bit gray,
gray+alpha, RGB and RGBA PNG up to 2048x2048 and PCM16 mono/stereo WAV
(8-48 kHz, up to 60 seconds, subject to byte cap) are supported. Other formats
fail closed. The worker has bounded input, output, memory and CPU limits
(POSIX rlimits; Windows Job Object); this is **process separation and resource
limiting, not an OS filesystem/network sandbox**. Keep decoding disabled
for untrusted content until platform isolation and audits are complete.

Presentation supports cinematic or compact view, dialogue font size, cross
fade into displayed images, dialogue fade, and optional location ambience.
No mod code can instantiate GUI nodes. The cache retains at most 32 MiB of
encoded raw responses per UI instance and discards it on capacity overflow.
The Python reference frontend validates the ambience field but does not play it.
Desktop accessibility/pixel inspection and Windows execution remain manual tasks.

## Debugging

The trusted native manager writes newline-delimited JSON in the library's
logs folder:

- engine-debug.jsonl: timestamp (Unix milliseconds), operation, result
  (begin/ok/error), duration_ms, bounded error message.
- engine-debug.previous.jsonl: previous log, rotated at approximately 1 MiB.
- Godot's user data directory contains ui-debug.log (location printed in
  Settings), with operation start/end, process exit/status, UI errors, and gameplay action
  types/ticks (not the raw game command or dialogue). Settings includes an
  Open UI log folder button. The top-bar Debug logs button opens the native
  log directory or falls back to the UI log directory. The default Godot
  user data location on Windows is `%APPDATA%\Godot\app_userdata\Dating Sim Engine`.
  If launched with the example command above, the engine logs are under
  `%LOCALAPPDATA%\DatingSimEngine\native-library\logs`.

Logs are best-effort; failure to write them does not change gameplay or
transactions. Review the logs before sharing (error messages may contain
local paths or mod IDs). No raw command payloads, save data, vault values,
authorization keys or download response bodies are logged. Include the two
native log files, UI log, Git commit, operating system, and a short description
of the action that failed when asking for debugging help.

## GitHub catalog and download contract

The trusted native registry follows the existing catalog.json schema. A
repository's canonical numeric ID, pinned default-branch commit SHA and
catalog path form the identity. Each catalog is visited once; cycles and
aliases do not recurse indefinitely. Traversal has depth, request, response,
catalog, entry and reference budgets. Snapshot replacement in the local SQLite
database is all-or-nothing after successful discovery. A failed refresh
preserves the previous snapshot.

Example:

```json
{
  "schema_version": 1,
  "name": "My community catalog",
  "sources": [
    {"type": "catalog", "repository": "example/another-catalog", "path": "catalog.json"}
  ],
  "mods": [
    {"id":"example.character","repository":"example/character-mod","manifest":"mods/character/manifest.json"},
    {"id":"example.town","repository":"example/town-mod","manifest":"manifest.json","package":"dist/town.dsmod","sha256":"<64 lowercase hex characters>"}
  ]
}
```

The optional package and sha256 fields advertise an already packed data-only
file at the pinned commit. Without these fields, the host retrieves the
GitHub recursive tree for the pinned commit and downloads only the directory
containing the manifest. The source directory must contain only supported
regular data files; Git submodules, symlinks, executable mode, unsupported
extensions, ambiguous case-folded names, Git LFS content substitutions and
truncated trees fail closed. The Git blob SHA-1 and length are checked before
creating the standard container. There is no extraction into filesystem paths
from the repository. Source mods are limited to 512 files, 16 MiB per file,
64 MiB aggregate; packaged download cap 128 MiB and batch cap 256 MiB.
Packages are validated against the advertised manifest and SHA-256 where
provided. The HTTP transport is libcurl HTTPS to fixed public GitHub API/raw
hosts, verified TLS, no redirects/proxies, bounded time/size; public rate
limits apply. No authentication is implemented for private repos. SHA
consistency is not a signed publisher identity.

Review a compatibility plan; it includes one selected version per identity,
installed digest or pinned source, and a token calculated from the exact
selection. A mismatched/stale token or unexpected manifest/digest fails
before publishing. Installs are staged and the selected batch is indexed
transactionally, with no active profile change. A failed publish/commit may
leave recoverable orphan blobs; refresh is explicit. No mod can call network
APIs through the script language.

Nexus and LoversLab currently use canonical provider-specific web links and a
player-authorized import flow. They do not automatically scrape, bypass
membership/age gates, solve captchas, invent provider APIs, or download
arbitrary external archives. Nexus official API download-link entitlements
depend on account/file permissions; see https://api-docs.nexusmods.com/.
Direct API token integration and authenticated provider download transport
are still pending. A player must download through the provider and import
supported data; an arbitrary third-party archive is not supported.

## CLI examples

```powershell
$engine = ".\build\Debug\dating_manager.exe"
$library = "$env:LOCALAPPDATA\DatingSimEngine\native-library"
& $engine $library registry-refresh dusparr/dating-sim-repo-test
& $engine $library registry
'{"fixture.extension":"*"}' | & $engine $library remote-plan
# Review returned package origins, then send roots and exact returned token:
'{"roots":{"fixture.extension":"*"},"token":"<returned token>"}' | & $engine $library remote-install
& $engine $library remember my_loadout
& $engine $library loadouts
& $engine $library use-loadout my_loadout
& $engine $library cleanup-preview
# After approving:
& $engine $library cleanup
```

The user-facing native library resides in a private local folder; it rejects
static filesystem links/reparse points but is not a security sandbox against
unrelated same-account filesystem races. Removal refuses packages in the
active profile. Loadouts retain immutable compiled-profile hashes, even when
a nonactive source package is removed. Cleanup considers only verified
unreferenced profile and save blobs; package orphans remain recoverable with
refresh. Explicit removal/cleanup are bounded and nonrecursive, not full
automatic garbage collection. Failed file deletion may leave unused blobs or
stale nonactive cache mappings, which can be repaired with normal refresh or
recompilation.

The local test suite uses injected GitHub responses, not live accounts or
remote traffic. Windows build/runtime and actual graphical desktop interaction
are separate manual verification tasks; Godot headless integration smoke checks
the opening-screen controls and the native host play/save/restore bridge.


## Authoring and player tools

On the game status sidebar: Conversation history shows the last 64 lines and
choices, Quest journal lists revealed objectives, declared panels display data and optional validated controls. Inspect game state accepts an entity ID (initially the player)
and shows tag grants, ownership, relationships, session and last event trace
as selectable text. This is read-only trusted-host diagnostics, not an eval
console or mod scripting endpoint. Requests are recorded in the normal engine
debug log. The library's migration review takes the selected save and a new
slot name; activate the desired updated profile first. Review the fields that
changed and confirm to create a separate save.

With optional media enabled, the interface caches validated decoded textures
and WAV streams by pinned profile and entry (128 resources, 32 MiB raw byte
accounting). Least-recently-used entries are evicted rather than flushing the
entire cache. Cache hits reuse the resource without base64 decoding, image
allocation or audio reconstruction. Active resources, GPU overhead and
transient decoder buffers are outside the cache's raw-byte accounting.


## Systems demo and campaigns

Choose **Install systems demo** to load the four original Harbor Days
packages plus the optional systems mechanics (five packages total). In
Archive club, set notice level, choose a focus, submit a short note or
practice cataloguing. Travel to the campus to see NPC relationship changes.
With notice level set, chat with Alma and another character may interrupt.
The Relationship network and World encounters buttons show recorded edges
and recent encounter events. Tag-based world rules, not ad hoc UI code,
implement the interruption.

Enter an optional campaign ID (1–24 lowercase letters, digits or hyphen)
before opening the game. Campaign slots have a campaign_<id>_ prefix;
the save list can filter to that campaign. Quicksave writes one named slot,
autosave rotates three slots after every ten successful commands while
enabled. Restore the quicksave or any previous checkpoint from the library.
To start a fresh campaign, use an unused ID; an existing named campaign must
be restored from one of its own slots to avoid accidentally overwriting
another story. Explicit manual slots are also available.

For non-vault live games, choose an earlier command count and a new backup
slot, then review rollback. The trusted native host replays the original
pinned profile to that point and saves the full pre-rollback branch before
changing live state. Rollback does not synchronize or rewind external data.
Vault-bearing sessions cannot use live rollback. Save and command budgets
still apply, so very long campaigns remain a later milestone.
