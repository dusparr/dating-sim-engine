# Playable alpha — Windows test and mod authoring

## Start the game

From Developer PowerShell in the engine checkout, with MSVC, CMake, Godot 4.8,
OpenSSL Crypto, SQLite3, libcurl and zlib development libraries already locally
installed:

```powershell
.\tools\launch_windows.ps1 -Godot "C:\Godot\Godot.exe" -ToolchainFile "C:\vcpkg\scripts\buildsystems\vcpkg.cmake"
```

Omit -ToolchainFile if your local packages are already discoverable by CMake.
The launcher defaults to Release; existing engine/decoder executables are
reused unless -Rebuild or -Validate is requested. -Validate runs the full local
suite; -NoLaunch stops after building. Direct dependency paths are optional
as in native_check.ps1. The native library defaults to
%LOCALAPPDATA%\DatingSimEngine\native-library. See native-frontend.md for
debug-log locations. Windows execution still needs manual verification.

## Play the expanded demo

Install expanded demo in the opening library. Alternatively, discover
`dusparr/dating-sim-repo-test`, select `sample.guest` as the root, review the
remote download plan and explicitly approve it. The root pulls in the exact
compatible town, people and social modules. Inspect profile to list starts,
then activate Harbor Days (sample.people.harbor). Start at Harbor Station.

1. Travel to Seabrook College. Mira Vale is an adult visiting archivist whose
   schedule selects SCHOOL by tag, not by a location ID from her own package.
2. Select Mira in People and activities. The shared Chat action and her unique
   archive activity should both appear. Help catalog twice and loop back, then
   leave. Her affection toward you should be 10; your affection toward her stays 0.
3. Book Tea and travel stories at the Lantern Cafe. Travel there and wait until
   the displayed appointment is due. She moves to CAFE locations at noon.
4. Start the date and choose an answer; the appointment completes and affection
   rises to 13. Save to a named slot, return to the library, reopen the save.
5. In the library try inspecting the guest without its dependencies and observe
   missing dependency hints. An unsuccessful preview never replaces the active
   profile. Debug logs capture request/result/timing plus scenario, tick,
   activity/node context for game command failures and rule ID for rule-script failures.

The demo has deliberately original text and characters, data only; it works
with the existing color/text fallback. No artwork or music is distributed with
this increment. Assets remain optional and bounded; decoding untrusted assets
is disabled by default. The public repository transport is still to be tested
on a real Windows connection.

## Author workflow

Make an independent manifest, world.json and life.json (including further JSON
references where needed). Refer to the package example in examples/life/guest
and the scripting and life schemas. Declare dependencies on other mods that own
the mechanics you intend to use. Use tags for generic placement and activity
selection rather than hardcoding a particular location.

```powershell
python -m tools.mod_check --engine build/Release/dating_manager.exe --root "sample.guest=*" --start sample.people.harbor examples/life/town examples/life/people examples/life/social examples/life/guest
```

This uses the native packer and semantic preview, in a temporary library,
without touching your player installation. JSON output shows the validation
phase, selected packages and versions/digests, dependency edges, starting
scenarios and record counts. Missing-dependency hints are advisory rather
than a minimal proof of the resolution conflict. Exit 0 is a successful check;
exit 1 means a failure. Omitting --start checks content but not a specific
starting player's placement. The same engine still revalidates at activation.

Targeted native check (already-built host):

```powershell
python -m tools.native_alpha_check --engine build/Release/dating_manager.exe
```

Pass --no-scale for a short functional run. This test also covers 100 installed
and selected small data packages, including 16 additional scheduled characters.
Run the full suite periodically rather than after every content edit.
