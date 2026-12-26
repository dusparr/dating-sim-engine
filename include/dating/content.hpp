#pragma once
#include <compare>
#include "dating/package.hpp"
#include "dating/tags.hpp"
#include <functional>
#include <array>
namespace dating {
using ReadDocument=std::function<std::string(const std::string&)>;
bool valid_doc_name(std::string_view);
Json::Object load_documents(const ReadDocument&,const std::string& entry,const std::vector<std::string>& groups);
Json::Object load_package_documents(Pack&,const std::string& entry,const std::string& prefix,const std::vector<std::string>& groups);
extern const std::vector<std::string> world_groups,life_groups;
struct Version {
 std::array<std::string,3> parts;
 explicit Version(std::string_view);
 std::strong_ordering operator<=>(const Version&) const;
 bool operator==(const Version&) const=default;
};
bool version_matches(const Version&,std::string_view constraint);
bool valid_mod_id(std::string_view);
struct Dependency {std::string id,constraint;};
struct Manifest {
 std::string id,version,engine;std::vector<Dependency> dependencies;
 std::vector<std::string> conflicts,provides;Json source;
};
Manifest parse_manifest(const Json&);
using Roots=std::map<std::string,std::string,std::less<>>;
using Selection=std::map<std::string,Manifest,std::less<>>;
Selection resolve_dependencies(const std::vector<Manifest>&,const Roots&,const std::string& engine="0.1.0",std::size_t budget=10000);
struct ProfileContent {
 Selection manifests;
 std::map<std::string,Json::Object,std::less<>> world,life;
};
// Verifies container and lock, resolves exact package identities and loads document groups.
// Full life-record and script semantics are later migration phases.
ProfileContent load_profile(Pack&,const std::string& engine="0.1.0");
}
