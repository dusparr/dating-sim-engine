#include "dating/manager.hpp"
#include "dating/detail/manager_files.hpp"
#include "dating/detail/cli.hpp"
#include <openssl/evp.h>
#include <iostream>
#include <map>
#include <memory>

using namespace dating;
namespace {
int checks=0;
void check(bool b){++checks;if(!b)throw Error("registry assertion "+std::to_string(checks));}
template<class F>void rejects(F f){++checks;try{f();}catch(const std::exception&){return;}throw Error("expected registry rejection "+std::to_string(checks));}
Json j(std::string_view s){return parse_json(s);}
std::string git_hash(std::string_view bytes){
 std::string header="blob "+std::to_string(bytes.size());header.push_back('\0');header.append(bytes);
 unsigned char digest[EVP_MAX_MD_SIZE];unsigned size=0;if(EVP_Digest(header.data(),header.size(),digest,&size,EVP_sha1(),nullptr)!=1||size!=20)throw Error("test Git hash");
 std::string out;constexpr char h[]="0123456789abcdef";for(unsigned i=0;i<size;++i){out+=h[digest[i]>>4];out+=h[digest[i]&15];}return out;
}
}
DATING_CLI_MAIN{
 try{
  if(argc!=3)throw Error("registry test LIBRARY REFERENCE_SOURCE");
  std::filesystem::path root=argv[1],reference=argv[2];ModManager manager(root);
  auto sha=std::string(40,'a'),tree=std::string(40,'b'),sha2=std::string(40,'c'),tree2=std::string(40,'d');
  std::map<std::string,std::string> replies;auto set=[&](std::string url,Json body){replies.emplace(std::move(url),dump_json_ascii(body));};
  std::string api="https://api.github.com/repos/",raw="https://raw.githubusercontent.com/",repo="owner/root",child="owner/child",p=raw+repo+"/"+sha+"/",q=raw+child+"/"+sha2+"/";
  set(api+repo,j(R"({"id":1,"full_name":"owner/root","default_branch":"main"})"));set(api+child,j(R"({"id":2,"full_name":"owner/child","default_branch":"main"})"));
  set(api+repo+"/commits/main",Json(Json::Object{{"sha",Json(sha)},{"commit",Json(Json::Object{{"tree",Json(Json::Object{{"sha",Json(tree)}})}})}}));
  set(api+child+"/commits/main",Json(Json::Object{{"sha",Json(sha2)},{"commit",Json(Json::Object{{"tree",Json(Json::Object{{"sha",Json(tree2)}})}})}}));
  Json::Array ads,files;
  // All source files are original bundled examples, never extracted from an archive.
  for(auto mod:{"town","people","social"}){
   auto directory=reference/mod;auto prefix=std::string("mods/")+mod+"/";
   for(auto& entry:std::filesystem::recursive_directory_iterator(directory))if(entry.is_regular_file()){
    auto rel=entry.path().lexically_relative(directory).generic_string(),path=prefix+rel;
    auto bytes=detail::read_file_bounded(entry.path(),16u*1024u*1024u);replies.emplace(p+path,bytes);
    files.emplace_back(Json::Object{{"path",Json(path)},{"mode",Json("100644")},{"type",Json("blob")},{"sha",Json(git_hash(bytes))},{"size",Json(static_cast<std::int64_t>(bytes.size()))}});
   }
   Json::Object ad{{"id",Json(std::string("sample.")+mod)},{"repository",Json(repo)},{"manifest",Json(prefix+"manifest.json")}};
   if(std::string_view(mod)=="town"){
    detail::Stage stage(root/"packages");auto output=stage.path()/"input.dsmod";detail::build_mod(directory,output);
    auto bytes=detail::read_file_bounded(output,128u*1024u*1024u);ad.emplace("package",Json("town.dsmod"));ad.emplace("sha256",Json(sha256(bytes)));replies.emplace(p+"town.dsmod",std::move(bytes));
   }
   ads.emplace_back(std::move(ad));
  }
  set(api+repo+"/git/trees/"+tree+"?recursive=1",Json(Json::Object{{"sha",Json(tree)},{"truncated",Json(false)},{"tree",Json(std::move(files))}}));
  set(p+"catalog.json",Json(Json::Object{{"schema_version",Json(std::int64_t(1))},{"name",Json("Root")},{"sources",j(R"([{"type":"catalog","repository":"OWNER/ROOT","path":"catalog.json"},{"type":"catalog","repository":"owner/child","path":"catalog.json"}])")},{"mods",Json(std::move(ads))}}));
  set(q+"catalog.json",j(R"({"schema_version":1,"name":"Child","sources":[{"type":"catalog","repository":"owner/root","path":"catalog.json"}],"mods":[]})"));
  std::size_t requests=0;RegistryFetch fetch=[&](const std::string& url,std::size_t cap){++requests;auto it=replies.find(url);if(it==replies.end()||it->second.size()>cap)throw Error("unexpected fixture fetch");return it->second;};
  auto info=manager.update_registry(repo,fetch);check(info.at("catalogs")==Json(std::int64_t(2))&&info.at("edges")==Json(std::int64_t(3)));
  check(manager.registry().at("mods").as<Json::Array>().size()==3);
  auto snapshot=manager.registry();auto old=replies.at(q+"catalog.json");replies.at(q+"catalog.json")="{}";
  rejects([&]{manager.update_registry(repo,fetch);});check(manager.registry()==snapshot);replies.at(q+"catalog.json")=old;
  Roots roots{{"sample.social","*"}};auto plan=manager.remote_plan(roots);check(plan.at("packages").as<Json::Array>().size()==3);
  auto token=plan.at("token").as<std::string>();auto count=requests;rejects([&]{manager.install_remote(roots,std::string(64,'0'),fetch);});check(requests==count);
  old=replies.at(p+"town.dsmod");replies.at(p+"town.dsmod")="invalid";
  rejects([&]{manager.install_remote(roots,token,fetch);});check(manager.installed().empty());replies.at(p+"town.dsmod")=old;
  // A failed source transfer also rolls back all index writes.
  auto manifest=p+"mods/social/manifest.json";old=replies.at(manifest);replies.at(manifest)+=" ";
  rejects([&]{manager.install_remote(roots,token,fetch);});check(manager.installed().empty());replies.at(manifest)=old;
  check(manager.install_remote(roots,token,fetch).as<Json::Array>().size()==3);
  auto active=manager.activate(roots,"sample.people.harbor",0);auto first=manager.load();check(first.player_view().at("actions").as<Json::Array>().size()>0);
  auto saved=manager.save_game("first",active.digest,first);auto loadout=manager.remember_loadout("original");check(loadout.at("profile")==Json(active.digest));
  auto m=manager.installed().front();rejects([&]{manager.remove_package(m.digest);});
  // Create a second profile, then protect it through a save while collecting.
  auto fixture=j(R"({"id":"test.extra","version":"1.0.0","engine":"*","dependencies":[],"conflicts":[],"provides":[]})");
  detail::Stage stage(root/"packages");auto output=stage.path()/"input.dsmod";detail::build_mod_entries({{"manifest.json",dump_json_ascii(fixture)}},output);
  auto extra=manager.install(output);auto second=manager.activate({{"sample.social","*"},{"test.extra","*"}},"sample.people.harbor",3);
  check(second.digest!=active.digest);auto second_game=manager.load();manager.save_game("other",second.digest,second_game);
  check(manager.activate_loadout("original").digest==active.digest);
  manager.remove_package(extra.digest);check(manager.installed().size()==3);check(manager.restore_save("other").snapshot()==second_game.snapshot());
  check(manager.cleanup().at("files").as<Json::Array>().empty());manager.forget_save("other");
  check(manager.cleanup().at("files").as<Json::Array>().size()==2);
  auto clean=manager.cleanup(true);check(clean.at("files").as<Json::Array>().size()==2);check(manager.cleanup().at("files").as<Json::Array>().empty());
  check(manager.restore_save(saved.name).snapshot()==first.snapshot());manager.forget_loadout("original");check(manager.loadouts().as<Json::Array>().empty());
  check(provider_link(j(R"({"provider":"nexus","game":"dating-sim","mod_id":"42"})")).at("url")==Json("https://www.nexusmods.com/dating-sim/mods/42?tab=files"));
  check(provider_link(j(R"({"provider":"loverslab","file":"42-example"})")).at("url")==Json("https://www.loverslab.com/files/file/42-example/"));
  rejects([&]{provider_link(j(R"({"provider":"nexus","game":"../bad","mod_id":"42"})"));});
  rejects([&]{github_fetch("http://localhost/file",64);});
  rejects([&]{discover_github(repo,fetch,1);});
  std::cout<<checks<<" native registry/download/loadout/cleanup assertions passed (injected GitHub responses)\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
