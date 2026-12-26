#pragma once
#include "dating/content.hpp"
#include <functional>
namespace dating {
// Host-only fetch; the production transport permits GitHub HTTPS endpoints only.
// Tests inject responses without contacting a server.
using RegistryFetch=std::function<std::string(const std::string&,std::size_t)>;
std::string github_fetch(const std::string&,std::size_t);
struct RemoteMod {
 std::string repository_id,repository,commit,tree,path,package,digest;
 Manifest manifest;
 Json document()const;
};
RemoteMod parse_remote(const Json&);
struct RegistrySnapshot {
 std::vector<RemoteMod> mods;
 std::size_t catalogs=0,edges=0,requests=0;
};
RegistrySnapshot discover_github(std::string_view repository,const RegistryFetch&,std::size_t request_limit=512);
using SourceEntries=std::map<std::string,std::string,std::less<>>;
// Source directory downloads are never extracted. They are streamed into the
// data container as validated names and bounded blobs.
SourceEntries fetch_source(const RemoteMod&,const RegistryFetch&);
std::string fetch_package(const RemoteMod&,const RegistryFetch&);
Json provider_link(const Json& request);
}
