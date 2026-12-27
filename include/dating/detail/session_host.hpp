#pragma once
#include "dating/manager.hpp"
#include "dating/detail/debug_log.hpp"
#include <iostream>
#include <algorithm>
namespace dating::detail {
inline std::string read_line_bounded(std::istream& in,std::size_t limit){
 std::string line;for(char c;in.get(c);){if(c=='\n')return line;if(line.size()>=limit)throw Error("host frame budget");line+=c;}
 if(!line.empty())throw Error("incomplete host frame");
 return {};
}
inline Json session_view(const LifeGame& game,std::string const& profile,std::optional<Json::Object> const& expected){
 auto result=Json(Json::Object{{"profile",Json(profile)},{"view",game.player_view()},{"journal_count",Json(static_cast<std::int64_t>(game.journal().size()))},{"vault_enabled",Json(game.vault_snapshot().has_value())},{"vault_dirty",Json(expected&&game.vault_snapshot()!=expected)}});
 if(dump_json_ascii(result).size()>7u*1024u*1024u)throw Error("session view budget");
 return result;
}
inline std::string campaign_name(const Json& j){
 auto name=j.as<std::string>();
 if(name.empty()||name.size()>24||!std::all_of(name.begin(),name.end(),[](char c){return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-';}))throw Error("campaign ID: use 1-24 lowercase letters, digits or hyphen");
 return name;
}
inline int serve_session(const std::filesystem::path& root){
 ModManager manager(root);
 std::optional<LifeGame> game;std::string profile,campaign;bool autosave=false;std::optional<DataVault> vault;std::optional<Json::Object> expected;
 for(;;){
  std::string line;try{line=read_line_bounded(std::cin,65536);}catch(...){debug_log(root,"session-frame","error","invalid frame");return 1;}
  if(line.empty())return std::cin.eof()?0:1;
  std::string op="session-invalid";auto start=std::chrono::steady_clock::now();
  auto elapsed=[&]{return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count();};
  try{
   auto req=parse_json(line,{65536,8192,32});auto action=req.at("op").as<std::string>();
   if(action=="open"||action=="command"||action=="view"||action=="save"||action=="flush"||action=="close"||action=="inspect"||action=="quicksave"||action=="rollback")op="session-"+action;
   debug_log(root,op,"begin","");
   Json result;
   if(action=="open"){
    fields(req,{"op"},{"slot","digest","vault_folder","campaign","autosave"});
    auto selected=req.get("campaign")?campaign_name(req.at("campaign")):std::string();
    bool auto_enabled=req.get("autosave")&&req.at("autosave").as<bool>();
    if(auto_enabled&&selected.empty())throw Error("autosave requires named campaign");
    if(!selected.empty()){
     auto prefix="campaign_"+selected+"_";auto slot=req.get("slot");
     for(auto& existing:manager.saves())if(existing.name.starts_with(prefix)&&(!slot||!slot->as<std::string>().starts_with(prefix)))throw Error("campaign already has saves; restore its slot or choose a new campaign ID");
    }
    if(game)throw Error("close current session before opening");
    std::optional<DataVault> candidate_vault;std::optional<Json::Object> disk;
    if(auto f=req.get("vault_folder")){auto& folder=f->as<std::string>();if(folder.size()>4096||folder.find('\0')!=folder.npos)throw Error("vault folder identity");
     candidate_vault.emplace(std::filesystem::path(std::u8string(folder.begin(),folder.end())));disk=candidate_vault->read();}
    std::string pinned;
    auto candidate=[&]{
     if(auto slot=req.get("slot")){
      if(!req.get("digest"))throw Error("save slot requires digest");
      auto digest=req.at("digest").as<std::string>();for(auto& row:manager.saves())if(row.name==slot->as<std::string>()&&row.digest==digest){pinned=row.profile;return manager.restore_save(row.name,disk.has_value(),digest);}
      throw Error("save slot changed; reopen");
     }
     if(req.get("digest"))throw Error("unexpected save digest");
     auto active=manager.active();pinned=active.digest;auto g=manager.load_profile(active);if(disk)g.enable_vault(*disk);return g;
    }();
    if(disk&&req.get("slot")){
     if(!candidate.vault_snapshot())throw Error("save has no storage grant; restore without a folder");
     auto initial=parse_json(candidate.save()).at("vault_initial").as<Json::Object>();
     if(*disk!=initial&&disk!=candidate.vault_snapshot())throw Error("approved vault differs from saved initial and resulting values");
    }
    result=session_view(candidate,pinned,disk);
    game.emplace(std::move(candidate));profile=std::move(pinned);vault=std::move(candidate_vault);expected=std::move(disk);campaign=std::move(selected);autosave=auto_enabled;
   }else if(action=="close"){
    fields(req,{"op"});debug_log(root,op,"ok","",elapsed());
    std::cout<<R"({"ok":true,"data":null})"<<std::endl;return 0;
   }else{
    if(!game)throw Error("no live session");
    if(action=="command"){
     fields(req,{"op","command"});
     auto candidate=*game;candidate.command(req.at("command"));
     result=session_view(candidate,profile,expected); // Reject even if presentation fails; retain the old state.
     if(autosave&&candidate.journal().size()%10==0){
      auto o=result.as<Json::Object>();
      try{auto slot="campaign_"+campaign+"_auto"+std::to_string((candidate.journal().size()/10-1)%3);
       o.emplace("autosaved",manager.save_game(slot,profile,candidate).summary());
       debug_log(root,"session-autosave","ok","");
      }catch(const std::exception& e){debug_log(root,"session-autosave","error",e.what());o.emplace("autosave_failed",Json(true));}
      result=Json(std::move(o));
     }
     *game=std::move(candidate);
    }else if(action=="view"){fields(req,{"op"});result=session_view(*game,profile,expected);}
    else if(action=="inspect"){fields(req,{"op","entity"});result=game->diagnostics(req.at("entity").as<std::string>());}
    else if(action=="quicksave"){
     fields(req,{"op"});if(campaign.empty())throw Error("quicksave requires named campaign");
     result=session_view(*game,profile,expected);auto o=result.as<Json::Object>();
     o.emplace("saved",manager.save_game("campaign_"+campaign+"_quick",profile,*game).summary());result=Json(std::move(o));
    }else if(action=="rollback"){
     fields(req,{"op","keep","expected_count","backup"});
     auto count=static_cast<std::size_t>(bounded_integer(req.at("expected_count"),1,1024));
     auto keep=static_cast<std::size_t>(bounded_integer(req.at("keep"),0,1023));
     if(count!=game->journal().size())throw Error("rollback review changed");
     auto candidate=manager.rewind_game(profile,*game,keep);
     result=session_view(candidate,profile,expected);auto o=result.as<Json::Object>();
     // Preserve the entire prior branch under a fresh slot before switching the live game.
     o.emplace("backup",manager.save_game(req.at("backup").as<std::string>(),profile,*game,true).summary());
     result=Json(std::move(o));*game=std::move(candidate);
    }
    else if(action=="save"){fields(req,{"op","slot"});result=session_view(*game,profile,expected);auto o=result.as<Json::Object>();o.emplace("saved",manager.save_game(req.at("slot").as<std::string>(),profile,*game).summary());result=Json(std::move(o));}
    else if(action=="flush"){
     fields(req,{"op"});if(!vault||!expected||!game->vault_snapshot())throw Error("storage not approved for session");
     auto next=*game->vault_snapshot();result=session_view(*game,profile,next);vault->write(next,*expected);expected=std::move(next);
    }else throw Error("unknown session operation");
   }
   // Live game frames contain only engine data, never executable instructions.
   auto out=dump_json_ascii(Json(Json::Object{{"ok",Json(true)},{"data",std::move(result)}}));
   if(out.size()>8u*1024u*1024u)throw Error("session response budget");
   std::cout<<out<<std::endl;debug_log(root,op,"ok","",elapsed());
  }catch(const std::exception& e){
   debug_log(root,op,"error",e.what(),elapsed());
   std::cout<<dump_json_ascii(Json(Json::Object{{"ok",Json(false)},{"error",Json(std::string("Session request rejected; see engine debug log"))}}))<<std::endl;
  }
  if(!std::cout)return 1;
 }
}
}
