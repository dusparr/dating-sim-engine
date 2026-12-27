#pragma once
#include "dating/life.hpp"
#include "dating/registry.hpp"
#include <memory>

namespace dating {
// Trusted host API, never a script capability. root is an engine-owned private
// directory. Cache blobs, SQLite and staging are not mod-writable locations.
struct InstalledMod {
 Manifest manifest;
 std::string digest;
 Json summary() const;
};
struct ActiveProfile {
 std::string digest,start;
 std::int64_t seed;
 Json summary() const;
};
struct SaveSlot {
 std::string name,digest,profile;
 Json summary() const;
};
class ModManager {
 struct Impl;
 std::unique_ptr<Impl> impl_;
public:
 explicit ModManager(const std::filesystem::path& root);
 ~ModManager();
 ModManager(const ModManager&)=delete;
 ModManager& operator=(const ModManager&)=delete;
 // Copy and validate a data-only package or compile an author directory.
 InstalledMod install(const std::filesystem::path& package);
 InstalledMod install_directory(const std::filesystem::path& source);
 // Rebuild from content-addressed cache; all-or-nothing on invalid entries.
 std::vector<InstalledMod> refresh();
 std::vector<InstalledMod> installed() const;
 std::vector<InstalledMod> versions(std::string_view id) const;
 std::vector<InstalledMod> dependents(std::string_view id) const;
 std::vector<InstalledMod> plan(const Roots&) const;
 // Non-publishing semantic check of the selected profile.
 Json preview(const Roots&,std::string_view start={},std::int64_t seed=0)const;
 // Resolve, compile (or reuse), verify and instantiate before changing active.
 ActiveProfile activate(const Roots&,std::string_view start,std::int64_t seed=0);
 ActiveProfile active() const;
 LifeGame load() const;
 LifeGame load_profile(const ActiveProfile&)const;
 // Host-only registry and library administration.
 Json update_registry(std::string_view repository,const RegistryFetch& fetch=github_fetch);
 Json registry()const;
 Json remote_plan(const Roots&)const;
 Json install_remote(const Roots&,std::string_view approved_token,const RegistryFetch& fetch=github_fetch);
 Json loadouts()const;
 Json remember_loadout(std::string_view name);
 ActiveProfile activate_loadout(std::string_view name);
 void forget_loadout(std::string_view name);
 void forget_save(std::string_view name);
 void remove_package(std::string_view digest);
 Json cleanup(bool apply=false);
 std::string asset_blob(std::string_view profile,std::string_view entry)const;
 std::string trusted_png(std::string_view profile,std::string_view entry)const;

 // Explicit trusted-host save slots; preserve the original compiled profile.
 // Import is inert v2 JSON, verified by replay before publishing.
 std::vector<SaveSlot> saves() const;
 SaveSlot save_game(std::string_view slot,std::string_view profile,const LifeGame&,bool require_new=false);
 LifeGame rewind_game(std::string_view profile,const LifeGame&,std::size_t keep)const;
 SaveSlot import_save(std::string_view slot,std::string_view profile,std::string_view bytes);
 Json migration_preview(std::string_view source)const;
 SaveSlot migrate_save(std::string_view source,std::string_view destination,std::string_view token);
 std::string export_save(std::string_view slot) const;
 // Only a separately authorized player-facing host may set allow_vault.
 // Replay is in memory and never opens or flushes the external vault.
 LifeGame restore_save(std::string_view slot,bool allow_vault=false,std::string_view expected_digest={}) const;
};
Json installed_summaries(const std::vector<InstalledMod>&);
}
