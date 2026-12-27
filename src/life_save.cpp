#include "dating/life.hpp"

namespace dating {
namespace {
constexpr std::size_t max_save=1024u*1024u;
Json document_map(const LifeDocuments& docs){
 Json::Object o;for(auto& [k,v]:docs)o.emplace(k,Json(v));return Json(std::move(o));
}
}
std::string life_fingerprint(const ProfileContent& p,std::int64_t seed,std::string_view profile_identity){
 if(!profile_identity.empty()&&!valid_digest(profile_identity))throw Error("profile fingerprint identity");
 Json::Object deps;
 for(auto& [id,ds]:profile_dependencies(p)){Json::Array a;for(auto& d:ds)a.emplace_back(d);deps.emplace(id,Json(std::move(a)));}
 // Same policy identifier, content, dependency map and canonical JSON as Python Game.
 // Native playable profiles have uniform permissions and no standalone strict-mode overrides.
 auto life=p.life;for(auto& [id,doc]:life)for(auto group:{"quests","panels","relationship_seeds","encounters"})if(auto i=doc.find(group);i!=doc.end()&&i->second.as<Json::Array>().empty())doc.erase(i);
 return sha256(dump_json_ascii(Json(Json::Array{Json("shared-game-writes-v1"),document_map(p.world),document_map(life),Json(seed),
     Json(std::string(profile_identity)),Json(Json::Object{}),Json(std::move(deps))})));
}
LifeGame LifeGame::from_pack(Pack& pack,std::string_view start,std::int64_t seed){
 auto profile=load_profile(pack);validate_assets(profile,pack);return LifeGame(profile,start,seed,pack.fingerprint());
}
std::string LifeGame::save()const{
 Json::Array journal;
 for(auto& c:journal_){
  Json::Object args=c.as<Json::Object>();auto op=args.at("op");args.erase("op");
  journal.emplace_back(Json::Object{{"op",std::move(op)},{"args",Json(std::move(args))}});
 }
 auto out=dump_json_ascii(Json(Json::Object{{"schema",Json(std::int64_t(2))},{"fingerprint",Json(fingerprint_)},{"start",Json(start_id_)},
  {"seed",Json(seed_)},{"journal",Json(std::move(journal))},{"vault_initial",vault_initial_?Json(*vault_initial_):Json()}}));
 if(out.size()>max_save)throw Error("save byte budget");
 return out;
}
LifeGame LifeGame::restore(Pack& pack,std::string_view raw,bool allow_vault){
 auto j=parse_json(raw,{max_save,500000,64});fields(j,{"schema","fingerprint","start","seed","journal","vault_initial"});
 bounded_integer(j.at("schema"),2,2);
 auto& vault=j.at("vault_initial");if(!vault.is<std::nullptr_t>()&&!allow_vault)throw Error("save requires explicit player authorization");
 auto fp=j.at("fingerprint").as<std::string>();if(!valid_digest(fp))throw Error("save fingerprint");
 auto game=from_pack(pack,j.at("start").as<std::string>(),j.at("seed").as<std::int64_t>());
 if(game.fingerprint()!=fp)throw Error("save profile changed");
 if(!vault.is<std::nullptr_t>())game.enable_vault(vault.as<Json::Object>());
 for(auto& row:bounded_array(j.at("journal"),1024)){
  fields(row,{"op","args"});auto args=row.at("args").as<Json::Object>();if(!args.emplace("op",row.at("op")).second)throw Error("save command duplicate op");
  game.command(Json(std::move(args)));
 }
 return game;
}
}
