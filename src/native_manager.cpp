#include "dating/manager.hpp"
#include "dating/detail/cli.hpp"
#include "dating/detail/debug_log.hpp"
#include "dating/detail/session_host.hpp"
#include <openssl/evp.h>
#include <optional>
#include <array>
#include <charconv>
#include <iostream>

namespace {
std::optional<std::filesystem::path> input_file;
std::string read_input(std::size_t cap){
 if(input_file)return dating::detail::read_file_bounded(*input_file,cap);
 std::array<char,4096> buf{};std::string raw;
 while(std::cin){
  std::cin.read(buf.data(),static_cast<std::streamsize>(buf.size()));auto n=static_cast<std::size_t>(std::cin.gcount());
  if(n>cap-raw.size())throw dating::Error("manager input budget");
  raw.append(buf.data(),n);
 }
 if(std::cin.bad())throw dating::Error("manager input read");
 return raw;
}
dating::Roots roots_from(const dating::Json& parsed){dating::Roots roots;
 for(auto& [id,constraint]:parsed.as<dating::Json::Object>())roots.emplace(id,constraint.as<std::string>());
 return roots;
}
dating::Roots read_roots(){return roots_from(dating::parse_json(read_input(65536),{65536,1024,8}));}
std::int64_t seed_arg(const dating::detail::CliChar* arg){
 auto text=dating::detail::cli_ascii(arg);std::int64_t seed=0;
 auto result=std::from_chars(text.data(),text.data()+text.size(),seed);
 if(result.ec!=std::errc{}||result.ptr!=text.data()+text.size())throw dating::Error("invalid seed");
 return seed;
}
}
DATING_CLI_MAIN{
 using namespace dating;
 std::filesystem::path log_root;std::string operation="invalid";auto began=std::chrono::steady_clock::now();
 auto elapsed=[&]{return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-began).count();};
 try{
  if(argc>=5&&detail::cli_flag(argv[argc-2],"--input-file")){input_file=argv[argc-1];argc-=2;}
  if(argc<3){
   std::cerr<<"usage: dating_manager ROOT list|refresh|active|snapshot|install PACKAGE|pack-install DIRECTORY|versions ID|dependents ID|plan < roots.json|activate START SEED < roots.json|saves|save SLOT < commands.json|restore SLOT|import-save SLOT PROFILE_SHA < save.json|export-save SLOT\n";
   return 2;
  }
  auto cmd=detail::cli_ascii(argv[2]);operation=cmd;
  if(argc==3&&cmd=="session"){log_root=argv[1];return detail::serve_session(log_root);}
  bool valid=(argc==3&&(cmd=="list"||cmd=="refresh"||cmd=="active"||cmd=="snapshot"||cmd=="plan"||cmd=="preview"||cmd=="saves"||cmd=="registry"||cmd=="remote-plan"||cmd=="remote-install"||cmd=="provider-link"||cmd=="loadouts"||cmd=="cleanup-preview"||cmd=="cleanup"||cmd=="play"))||
             (argc==4&&(cmd=="install"||cmd=="pack-install"||cmd=="versions"||cmd=="dependents"||cmd=="save"||cmd=="restore"||cmd=="export-save"||cmd=="registry-refresh"||cmd=="remember"||cmd=="use-loadout"||cmd=="forget-loadout"||cmd=="forget-save"||cmd=="migration-preview"||cmd=="remove"))||
             (argc==5&&(cmd=="activate"||cmd=="migrate-save"||cmd=="import-save"||cmd=="trusted-image"||cmd=="asset-source"));
  if(!valid)throw Error("invalid manager command");
  log_root=argv[1];detail::debug_log(log_root,operation,"begin","");ModManager manager(argv[1]);Json result;
  if(cmd=="list")result=installed_summaries(manager.installed());
  else if(cmd=="refresh")result=installed_summaries(manager.refresh());
  else if(cmd=="active")result=manager.active().summary();
  else if(cmd=="snapshot")result=manager.load().snapshot();
  else if(cmd=="saves"){
   Json::Array slots;for(auto& slot:manager.saves())slots.push_back(slot.summary());result=Json(std::move(slots));
  }
  else if(cmd=="save"){
   auto info=manager.active();auto game=manager.load_profile(info);
   auto commands=parse_json(read_input(2u*1024u*1024u),{2u*1024u*1024u,500000,64});
   for(auto& command:bounded_array(commands,1024))game.command(command);
   result=manager.save_game(detail::cli_ascii(argv[3]),info.digest,game).summary();
  }
  else if(cmd=="migration-preview")result=manager.migration_preview(detail::cli_ascii(argv[3]));
  else if(cmd=="migrate-save"){auto request=parse_json(read_input(4096));fields(request,{"token"});result=manager.migrate_save(detail::cli_ascii(argv[3]),detail::cli_ascii(argv[4]),request.at("token").as<std::string>()).summary();}
  else if(cmd=="restore")result=manager.restore_save(detail::cli_ascii(argv[3])).snapshot();
  else if(cmd=="import-save")result=manager.import_save(detail::cli_ascii(argv[3]),detail::cli_ascii(argv[4]),read_input(1024u*1024u)).summary();
  else if(cmd=="export-save"){std::cout<<manager.export_save(detail::cli_ascii(argv[3]))<<'\n';detail::debug_log(log_root,operation,"ok","",elapsed());return 0;}
  else if(cmd=="registry")result=manager.registry();
  else if(cmd=="registry-refresh")result=manager.update_registry(detail::cli_ascii(argv[3]));
  else if(cmd=="remote-plan")result=manager.remote_plan(read_roots());
  else if(cmd=="remote-install"){
   auto request=parse_json(read_input(65536),{65536,1024,8});fields(request,{"roots","token"});
   result=manager.install_remote(roots_from(request.at("roots")),request.at("token").as<std::string>());
  }
  else if(cmd=="provider-link")result=provider_link(parse_json(read_input(4096)));
  else if(cmd=="loadouts")result=manager.loadouts();
  else if(cmd=="remember")result=manager.remember_loadout(detail::cli_ascii(argv[3]));
  else if(cmd=="use-loadout")result=manager.activate_loadout(detail::cli_ascii(argv[3])).summary();
  else if(cmd=="forget-loadout"){manager.forget_loadout(detail::cli_ascii(argv[3]));result=Json(true);}
  else if(cmd=="forget-save"){manager.forget_save(detail::cli_ascii(argv[3]));result=Json(true);}
  else if(cmd=="remove"){manager.remove_package(detail::cli_ascii(argv[3]));result=Json(true);}
  else if(cmd=="cleanup-preview"||cmd=="cleanup")result=manager.cleanup(cmd=="cleanup");
  else if(cmd=="play"){
   auto request=parse_json(read_input(2u*1024u*1024u));fields(request,{"commands"},{"profile","base_slot","base_digest","save_as"});
   std::string profile;
   auto game=[&]{
    if(auto base=request.get("base_slot")){
     auto slot=base->as<std::string>();for(auto& row:manager.saves())if(row.name==slot){
      if(!request.get("base_digest")||request.at("base_digest").as<std::string>()!=row.digest)throw Error("save slot changed; reopen");
      profile=row.profile;return manager.restore_save(slot,false,row.digest);
     }
     throw Error("unknown save slot");
    }
    auto active=manager.active();profile=active.digest;return manager.load_profile(active);
   }();
   if(auto expected=request.get("profile");expected&&expected->as<std::string>()!=profile)throw Error("profile changed; reopen game");
   for(auto& command:bounded_array(request.at("commands"),1024))game.command(command);
   Json::Object out{{"profile",Json(profile)},{"view",game.player_view()}};
   if(auto name=request.get("save_as"))out.emplace("saved",manager.save_game(name->as<std::string>(),profile,game).summary());
   result=Json(std::move(out));
  }
  else if(cmd=="trusted-image"||cmd=="asset-source"){
   auto raw=cmd=="trusted-image"?manager.trusted_png(detail::cli_ascii(argv[3]),detail::cli_ascii(argv[4])):manager.asset_blob(detail::cli_ascii(argv[3]),detail::cli_ascii(argv[4]));
   std::string base64(4*((raw.size()+2)/3)+1,'\0');auto n=EVP_EncodeBlock(reinterpret_cast<unsigned char*>(base64.data()),reinterpret_cast<const unsigned char*>(raw.data()),static_cast<int>(raw.size()));
   if(n<0)throw Error("image encoding");
   base64.resize(static_cast<std::size_t>(n));result=Json(std::move(base64));
  }
  else if(cmd=="preview"){
   auto req=parse_json(read_input(65536),{65536,2048,8});fields(req,{"roots"},{"start","seed"});
   result=manager.preview(roots_from(req.at("roots")),req.get("start")?req.at("start").as<std::string>():std::string(),req.get("seed")?req.at("seed").as<std::int64_t>():0);
  }
  else if(cmd=="plan")result=installed_summaries(manager.plan(read_roots()));
  else if(cmd=="activate")result=manager.activate(read_roots(),detail::cli_ascii(argv[3]),seed_arg(argv[4])).summary();
  else if(cmd=="versions")result=installed_summaries(manager.versions(detail::cli_ascii(argv[3])));
  else if(cmd=="dependents")result=installed_summaries(manager.dependents(detail::cli_ascii(argv[3])));
  else if(cmd=="install")result=manager.install(argv[3]).summary();
  else if(cmd=="pack-install")result=manager.install_directory(argv[3]).summary();
  std::cout<<dump_json(result)<<'\n';detail::debug_log(log_root,operation,"ok","",elapsed());return 0;
 }catch(const std::exception& e){if(!log_root.empty())detail::debug_log(log_root,operation,"error",e.what(),elapsed());std::cerr<<"manager rejected: "<<e.what()<<'\n';return 1;}
}
