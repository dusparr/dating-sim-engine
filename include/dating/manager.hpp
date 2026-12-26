#pragma once
#include "dating/life.hpp"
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
 // Resolve, compile (or reuse), verify and instantiate before changing active.
 ActiveProfile activate(const Roots&,std::string_view start,std::int64_t seed=0);
 ActiveProfile active() const;
 LifeGame load() const;
};
Json installed_summaries(const std::vector<InstalledMod>&);
}
