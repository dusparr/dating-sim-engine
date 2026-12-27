# Shared game permissions and optional local mod storage

## Engine policy

All enabled packages in a playable Game profile have the **same game-state write permissions**. They can read and modify any existing character's typed stats, item stacks, directed relationships and existing mod namespaces through validated engine capabilities. A mod can react to another mod's tags and interrupt eligible activities or emit logical action records. No character or stat definition owner has special runtime write rights. Declaration ownership remains for IDs, duplicate detection, package references, and export dependency identity: it is not a runtime state ACL. Reserve host, static and runtime identifiers; unknown entities and unloaded integer namespaces cannot be written. Tag grants retain their source; revoke_tag removes only that source's grant, so static/derived tags and multiple independent grants are not erased accidentally. Normal bounds, type checks, proximity, activity arbitration and transaction limits apply to everyone.

The low-level World demonstration retains the previous optional strict host policy for standalone testing; the playable Game always uses shared_writes=True. The standalone EventRegistry can likewise be run with its historical owner callback. Those are not per-mod permissions in the actual game profile.

This policy permits cooperative crossover mechanics, but also means malicious or incompatible mods can spoil gameplay or change another mod's progress. Only activate content collections you trust, and keep backups. Shared game writes never authorize operating-system access.

## Optional data folder

Persistence outside the ordinary game save is disabled by default. In the mod library, the player can choose **Allow data folder** and explicitly confirm the shared grant. Recommend a dedicated, otherwise empty directory. All enabled mods get the same storage API; there are no per-mod folder privileges. The selection applies to new sessions or an explicitly authorized save load. The current session retains its original grant. Revoke folder access ends any authorized current session after confirmation (save first) and clears the grant. Permission is not saved in mod manifests or automatically remembered across launches.

Scripts cannot find, select, list or directly open filesystem paths. The trusted host opens only one fixed engine-owned file, .dating-sim-mod-data.json, in the approved directory. File contents are bounded JSON data, not executable scripts. The engine rejects unrecognized existing files, linked files, excessive sizes and stale expected data; write uses a temporary file in the same directory and atomic replacement. The Python host uses directory-relative pinned operations when available, with an identity-checked fallback elsewhere; native file handling uses POSIX descriptor-relative or Windows handle-relative operations and fails closed on unsupported platforms. The Windows backend requires a dedicated local NTFS/ReFS folder on Windows 10/11, rejects redirected/reparse-point ancestors and linked files, and checks the approved directory identity on each operation. The host does not expose generic file, process, DLL/SO, network or shell interfaces.

## Safe Script life hooks

| Function | Behavior |
|---|---|
| vault_enabled() | True if the player authorized storage for this session; otherwise False. |
| vault_read(key, default=False) | Read a shared value, or the provided default if absent. |
| vault_write(key, value) | Stage a replacement in the shared storage map and return the value. |
| vault_delete(key) | Delete a shared key; returns True if it existed. |

Use these only in life activity/minigame hooks. Without opt-in, read/write/delete raise an error; prefer guard checks for portable mods. Keys use the existing bounded lowercase identifier grammar (letters/digits/dots/underscores, not filenames). All packages can read and write any valid key; namespace by convention for compatibility. Values are bounded integers, booleans, strings, flat lists or string-keyed maps of scalar values. At most 256 keys, 16 KiB encoded per value, 256 KiB overall. No nested object trees, raw binary content, code objects or host handles.

~~~python
if vault_enabled():
    wins = vault_read("my_mod.festival_wins", 0)
    vault_write("my_mod.festival_wins", wins + 1)
~~~

Writes are transactional and staged only in session memory; failed hooks roll back staged changes along with the game state. The player clicks **Write mod data** to flush to disk. This intentionally prevents an arbitrary script from directly performing I/O or silently rewriting files; a fresh session reads the prior committed vault. The host checks the expected disk snapshot before overwriting; a concurrent-process locking protocol and independent platform security audits are not implemented.

## Saves

Version 2 journals include the starting vault snapshot (not a path or grant). Replay uses the snapshot, not current disk contents, and never writes the actual folder. A save requiring storage must be explicitly authorized again before loading. The desktop checks that the currently selected vault matches either the saved starting or replayed resulting data before allowing that session to sync. Saves created under the older schema or game permission policy require a migration not yet implemented. Treat all shared storage values as visible to every enabled mod; do not put passwords or private data in the vault. The native manager can store a live authorized game in a managed save slot, bound to its original profile digest. Its ordinary CLI import/restore commands refuse vault-bearing save data. A trusted UI host must obtain a fresh explicit grant for a vault-enabled restore and check the actual approved folder/snapshot before permitting a flush; slot persistence/replay alone does not grant or perform external file access.

## Reference

The updated Festival ring toss increments sample.social.festival_wins after a win only if storage is enabled. The same package plays without the folder. The tests cover unapproved storage, rollback, staged writes, replay, path traversal, malformed existing files, symlinks/hardlinks, and quota limits. The C++20 candidate now supports staged vault values and a separate native DataVault host service for POSIX and Windows; POSIX-tested cross-language file compatibility preserves the existing JSON format. The native file service fails closed on unsupported platforms, and native save replay accepts authorized vault snapshots. Windows backend source and platform-specific test fixtures are implemented, but real Windows build and runtime testing remain pending. The Godot desktop now exposes a single-use folder grant, save authorization, explicit flush and revoke controls backed by the native DataVault service. The Python desktop remains a reference implementation with its own file service. Independent OS-level hostile-content sandbox and platform security audits remain required.
