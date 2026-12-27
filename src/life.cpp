#include "dating/life.hpp"
#include <algorithm>

namespace dating {
std::string life_fingerprint(const ProfileContent&,std::int64_t,std::string_view);
namespace {
using script::Value;
using script::Fuel;
constexpr auto lim=script::integer_limit;
const std::string& str(const Json& v){return v.as<std::string>();}
std::int64_t num(const Json& v,std::int64_t lo=-lim,std::int64_t hi=lim){return bounded_integer(v,lo,hi);}
bool contains(const std::vector<std::string>& a,std::string_view s){return std::find(a.begin(),a.end(),s)!=a.end();}
Json optional_json(const std::optional<std::string>& v){return v?Json(*v):Json();}
Json strings(const std::vector<std::string>& v){Json::Array a;for(auto& s:v)a.emplace_back(s);return Json(std::move(a));}
template<class M,class K,class V> void store_value(M& map,K k,V value){
 if(!map.contains(k)&&map.size()>=20000)throw Error("life sparse state budget");
 map.insert_or_assign(std::move(k),std::move(value));
}
std::string get_key(std::string_view prefix,std::string_view field){return LifeContent::program_key(prefix,field);}
void arity(const Value::List& a,std::size_t min,std::size_t max){if(a.size()<min||a.size()>max)throw Error("life capability arity");}
void arity(const Value::List& a,std::size_t n){arity(a,n,n);}
const std::string& string_arg(const Value::List& a,std::size_t i){return a.at(i).as<std::string>();}
std::int64_t int_arg(const Value::List& a,std::size_t i){return a.at(i).as<std::int64_t>();}
}
LifeGame::LifeGame(const ProfileContent& p,std::string_view start_id,std::int64_t seed,std::string_view profile_identity):
 deps_(profile_dependencies(p)),seed_(seed),start_id_(start_id),world(p.world,seed){
 content_=std::make_shared<const LifeContent>(world,p.life);
 fingerprint_=life_fingerprint(p,seed,profile_identity);
 auto& s=content_->record("starts",start_id);player=str(s.at("player"));
 world.positions[player]=str(s.at("location"));world.advance(num(s.at("tick"),0,lim),{player});
 if(!can_enter(str(s.at("location"))))throw Error("ineligible starting location");
 for(auto& [id,s]:content_->records("relationship_seeds"))set_relation(str(s.at("actor")),str(s.at("target")),str(s.at("dimension")),num(s.at("value")));
 update_quests();
}
void LifeGame::append_trace(Trace t){
 if(t.size()>1024-trace_.size())throw Error("command trace budget");
 trace_.insert(trace_.end(),std::make_move_iterator(t.begin()),std::make_move_iterator(t.end()));
}
void LifeGame::require_character(std::string_view id)const{require_id(id);if(!world.data.characters.contains(id))throw Error("unknown life character");}
Json LifeGame::stat(const std::string& actor,const std::string& d)const{
 require_character(actor);auto& s=content_->record("stats",d);auto it=values_.find({actor,d});return it==values_.end()?s.at("default"):it->second;
}
std::int64_t LifeGame::relation(const std::string& actor,const std::string& target,const std::string& d)const{
 require_character(actor);require_character(target);if(actor==target)throw Error("self relationship");
 auto& s=content_->record("relationships",d);auto it=relations_.find({actor,target,d});return it==relations_.end()?num(s.at("default")):it->second;
}
std::int64_t LifeGame::item_count(const std::string& actor,const std::string& d)const{
 require_character(actor);content_->record("items",d);auto it=items_.find({actor,d});return it==items_.end()?0:it->second;
}
Json LifeGame::set_stat(const std::string& c,const std::string& d,const Json& v){
 require_character(c);auto result=stat_value(content_->record("stats",d),v);store_value(values_,StatePair{c,d},result);return result;
}
std::int64_t LifeGame::set_relation(const std::string& actor,const std::string& target,const std::string& d,std::int64_t v){
 require_character(actor);require_character(target);if(actor==target)throw Error("self relationship");
 auto& s=content_->record("relationships",d);v=std::clamp(v,num(s.at("min")),num(s.at("max")));
 store_value(relations_,StateTriple{actor,target,d},v);relation_tags(actor,target,d);return v;
}
std::int64_t LifeGame::set_item(const std::string& c,const std::string& d,std::int64_t n){
 require_character(c);auto max=num(content_->record("items",d).at("max_stack"));
 if(n<0||n>max)throw Error("item count range");
 if(n)store_value(items_,StatePair{c,d},n);else items_.erase({c,d});return n;
}
std::string LifeGame::relation_entity(std::string_view a,std::string_view b){return "runtime.relationship."+sha256(std::string(a)+"|"+std::string(b));}
std::string LifeGame::relation_tags(const std::string& actor,const std::string& target,const std::string& d){
 auto entity=relation_entity(actor,target);auto& tags=world.data.tags;
 if(!tags.contains(entity))tags.register_entity(entity);
 auto source="host.rel."+sha256(d);auto v=relation(actor,target,d);
 std::set<std::string> declared,desired;
 for(auto& r:content_->record("relationships",d).at("tags").as<Json::Array>()){
  auto t=str(r.at("tag"));declared.insert(t);if(v>=num(r.at("min")))desired.insert(t);
 }
 for(auto& tag:declared)if(desired.contains(tag))tags.grant(entity,tag,source);else tags.revoke(entity,tag,source);
 return entity;
}
script::ScriptContext LifeGame::bindings(std::string_view partner)const{
 return {{"player",Value(player)},{"partner",Value(std::string(partner))},{"relationship",Value(relation_entity(partner,player))}};
}
std::pair<std::string,std::string> LifeGame::roles(const Json& e,std::string_view partner)const{
 auto map=[&](const Json& j){return str(j)=="player"?player:std::string(partner);};
 auto p=e.get("target");return {map(e.at("actor")),p?map(*p):std::string()};
}
Json LifeGame::measure(const Json& e,std::string_view partner)const{
 auto [a,b]=roles(e,partner);auto d=str(e.at("id")),kind=str(e.at("kind"));
 if(kind=="item")return Json(item_count(a,d));
 if(kind=="relationship")return Json(relation(a,b,d));
 return stat(a,d);
}
bool LifeGame::requirements(const Json& a,std::string_view partner)const{
 for(auto& e:a.at("requires").as<Json::Array>()){
  auto v=measure(e,partner);auto& threshold=e.at("value");auto op=str(e.at("op"));
  if(op=="eq"&&v!=threshold)return false;
  if(op=="ge"&&num(v)<num(threshold))return false;
  if(op=="le"&&num(v)>num(threshold))return false;
 }
 return true;
}
void LifeGame::effects(const Json& effects,std::string_view partner){
 for(auto& e:effects.as<Json::Array>()){
  auto [a,b]=roles(e,partner);auto d=str(e.at("id")),kind=str(e.at("kind"));
  auto v=str(e.at("op"))=="add"?Json(num(measure(e,partner))+num(e.at("value"))):e.at("value");
  if(kind=="item")set_item(a,d,v.as<std::int64_t>());
  else if(kind=="stat")set_stat(a,d,v);
  else{
   set_relation(a,b,d,v.as<std::int64_t>());
   auto ctx=bindings(partner);ctx.insert_or_assign("actor",Value(a));ctx.insert_or_assign("target",Value(b));
   ctx.insert_or_assign("entity",Value(relation_entity(a,b)));ctx.insert_or_assign("dimension",Value(d));
   append_trace(world.dispatch("relationship.changed",std::move(ctx)));
  }
 }
}
bool LifeGame::can_enter(std::string_view loc)const{
 auto l=world.data.locations.find(loc);if(l==world.data.locations.end())return false;
 if(!contains(world.data.candidates(player,{std::string(loc),{}}),loc)||world.data.characters.at(player).world!=l->second.world)return false;
 std::size_t occupied=0;for(auto& [id,p]:world.positions)if(id!=player&&p&&*p==loc)++occupied;
 return occupied<l->second.capacity;
}
bool LifeGame::busy()const{return session_||world.busy(player);}
void LifeGame::advance(std::int64_t minutes){if(minutes<1||minutes>10080)throw Error("wait range");append_trace(world.advance(tick()+minutes,{player}));}
std::optional<std::string> LifeGame::due(std::string_view activity,std::string_view partner)const{
 for(auto& [id,p]:appointments_)if(p.activity==activity&&p.partner==partner&&location()==p.location&&p.tick<=tick()&&tick()<p.tick+30&&!p.used)return id;
 return {};
}
std::vector<std::string> LifeGame::available(std::string_view partner,std::optional<std::string> loc,bool booking)const{
 auto here=loc?loc:location();std::vector<std::string> out;
 if(!here||partner==player||!world.data.characters.contains(partner))return out;
 if(!booking&&(!contains(world.nearby(player),partner)||busy()||world.busy(partner)))return out;
 for(auto& [id,a]:content_->records("activities")){
  if(!contains(world.data.candidates(player,read_selector(a.at("location"))),*here))continue;
  if(!world.data.tags.matches(partner,{tag_list(a.at("partner_tags")),{},{},false})||!requirements(a,partner))continue;
  if(a.at("appointment_only").as<bool>()&&!booking&&!due(id,partner))continue;
  out.push_back(id);
 }
 return out;
}
void LifeGame::hook(std::string_view key,Fuel& fuel,script::ScriptContext extra){
 if(!session_)throw Error("no life session");
 auto& s=*session_;auto owner=content_->owner(s.activity);auto ctx=bindings(s.partner);
 ctx.emplace("activity",Value(s.id));for(auto& [k,v]:extra)ctx.insert_or_assign(k,v);
 script::Capabilities caps;std::map<StateTriple,std::int64_t> changed;
 auto update_relation=[&](const std::string& a,const std::string& b,const std::string& d,std::int64_t n){
  auto old=relation(a,b,d),v=set_relation(a,b,d,n);
  if(old!=v){
   StateTriple k{a,b,d};if(!changed.contains(k)&&changed.size()>=32)throw Error("relationship event budget");
   changed.try_emplace(std::move(k),old);
  }return Value(v);
 };
 caps.emplace("get_stat",[&](const auto& a,Fuel&,std::size_t){arity(a,2);return Value::from_json(stat(string_arg(a,0),string_arg(a,1)));});
 caps.emplace("set_stat",[&](const auto& a,Fuel&,std::size_t){arity(a,3);return Value::from_json(set_stat(string_arg(a,0),string_arg(a,1),a[2].to_json()));});
 caps.emplace("add_stat",[&](const auto& a,Fuel&,std::size_t){
  arity(a,3);auto c=string_arg(a,0),d=string_arg(a,1);return Value::from_json(set_stat(c,d,Json(num(stat(c,d))+int_arg(a,2))));
 });
 caps.emplace("get_relation",[&](const auto& a,Fuel&,std::size_t){arity(a,3);return Value(relation(string_arg(a,0),string_arg(a,1),string_arg(a,2)));});
 caps.emplace("set_relation",[&](const auto& a,Fuel&,std::size_t){arity(a,4);return update_relation(string_arg(a,0),string_arg(a,1),string_arg(a,2),int_arg(a,3));});
 caps.emplace("add_relation",[&](const auto& a,Fuel&,std::size_t){
  arity(a,4);auto x=string_arg(a,0),y=string_arg(a,1),d=string_arg(a,2);return update_relation(x,y,d,relation(x,y,d)+int_arg(a,3));
 });
 caps.emplace("item_count",[&](const auto& a,Fuel&,std::size_t){arity(a,2);return Value(item_count(string_arg(a,0),string_arg(a,1)));});
 caps.emplace("add_item",[&](const auto& a,Fuel&,std::size_t){
  arity(a,3);auto c=string_arg(a,0),d=string_arg(a,1);return Value(set_item(c,d,item_count(c,d)+int_arg(a,2)));
 });
 caps.emplace("transfer_item",[&](const auto& a,Fuel&,std::size_t){
  arity(a,4);auto from=string_arg(a,0),to=string_arg(a,1),d=string_arg(a,2);auto n=int_arg(a,3);
  if(from==to||n<=0)throw Error("item transfer");
  auto source=item_count(from,d),target=item_count(to,d),max=num(content_->record("items",d).at("max_stack"));
  if(source<n||target+n>max)throw Error("item transfer range");
  set_item(from,d,source-n);return Value(set_item(to,d,target+n));
 });
 caps.emplace("inventory",[&](const auto& a,Fuel& f,std::size_t){
  arity(a,1);auto c=string_arg(a,0);require_character(c);auto& records=content_->records("items");f.spend(records.size());Value::Map out;
  for(auto& [id,spec]:records){auto n=item_count(c,id);if(n)out.emplace_back(id,Value(n));}return Value(std::move(out));
 });
 auto query=[&](std::optional<std::string> loc,const std::string& tag,std::int64_t offset,Fuel& f){
  require_tag(tag);if(offset<0||offset>512)throw Error("character query offset");f.spend(world.data.characters.size());
  Value::List out;std::int64_t i=0;for(auto& [c,d]:world.data.characters)if((!loc||world.location(c)==loc)&&world.data.tags.matches(c,{{tag},{},{},false})){
   if(i++>=offset&&out.size()<script::collection_limit)out.emplace_back(c);
  }return Value(std::move(out));
 };
 caps.emplace("characters_at",[&](const auto& a,Fuel& f,std::size_t){arity(a,2,3);auto loc=string_arg(a,0);if(!world.data.locations.contains(loc))throw Error("unknown query location");return query(loc,string_arg(a,1),a.size()==3?int_arg(a,2):0,f);});
 caps.emplace("find_characters",[&](const auto& a,Fuel& f,std::size_t){arity(a,1,2);return query({},string_arg(a,0),a.size()==2?int_arg(a,1):0,f);});
 caps.emplace("location_of",[&](const auto& a,Fuel&,std::size_t){arity(a,1);auto c=string_arg(a,0);require_character(c);return Value(world.location(c).value_or(""));});
 caps.emplace("game_tick",[&](const auto& a,Fuel&,std::size_t){arity(a,0);return Value(tick());});
 caps.emplace("call_export",[&](const auto& a,Fuel& f,std::size_t depth){
  arity(a,1,8);auto id=string_arg(a,0);content_->record("exports",id);auto& callee=content_->owner(id);
  auto it=deps_.find(owner);if(callee!=owner&&(it==deps_.end()||!it->second.contains(callee)))throw Error("export dependency denied");
  return content_->program(get_key(id,"export")).invoke(Value::List(a.begin()+1,a.end()),f,depth);
 });
 caps.emplace("random_int",[&](const auto& a,Fuel&,std::size_t){
  arity(a,2);auto lo=int_arg(a,0),hi=int_arg(a,1);if(lo>hi||s.draws>=4096)throw Error("random range/budget");
  auto h=sha256(std::to_string(seed_)+"|"+s.id+"|"+std::to_string(s.draws++));auto width=hi-lo+1;std::int64_t mod=0;
  for(char c:h)mod=(mod*16+(c<='9'?c-'0':c-'a'+10))%width;
  return Value(lo+mod);
 });
 auto mini=[&]() -> MiniSession& {if(!s.mini)throw Error("not a minigame");return *s.mini;};
 caps.emplace("game_get",[&](const auto& a,Fuel&,std::size_t){
  arity(a,1);auto& vars=mini().vars;auto i=vars.find(string_arg(a,0));if(i==vars.end())throw Error("unknown minigame variable");return Value::from_json(i->second);
 });
 caps.emplace("game_set",[&](const auto& a,Fuel&,std::size_t){
  arity(a,2);auto& vars=mini().vars;auto i=vars.find(string_arg(a,0));if(i==vars.end()||!a[1].scalar()||!Value::from_json(i->second).same_type(a[1]))throw Error("minigame variable type/name");
  i->second=a[1].to_json();return a[1];
 });
 caps.emplace("game_finish",[&](const auto& a,Fuel&,std::size_t){
  arity(a,1);auto result=string_arg(a,0);if(result.empty()||script::unicode_length(result)>64||mini().result)throw Error("minigame result");mini().result=result;return Value(result);
 });
 auto vault=[&]() -> Json::Object& {if(!vault_data_)throw Error("player has not authorized mod data");return *vault_data_;};
 caps.emplace("vault_enabled",[&](const auto& a,Fuel&,std::size_t){arity(a,0);return Value(vault_data_.has_value());});
 caps.emplace("vault_read",[&](const auto& a,Fuel&,std::size_t){
  arity(a,1,2);auto k=string_arg(a,0);require_id(k);auto& data=vault();auto it=data.find(k);
  return Value::from_json(vault_value(it!=data.end()?it->second:a.size()==2?a[1].to_json():Json(false)));
 });
 caps.emplace("vault_write",[&](const auto& a,Fuel& f,std::size_t){
  arity(a,2);auto k=string_arg(a,0);require_id(k);auto data=vault();auto value=vault_value(a[1].to_json());
  data.insert_or_assign(k,value);f.spend(32+data.size());vault_data_=validate_vault(data);return Value::from_json(value);
 });
 caps.emplace("vault_delete",[&](const auto& a,Fuel&,std::size_t){
  arity(a,1);auto k=string_arg(a,0);require_id(k);return Value(vault().erase(k)!=0);
 });
 world.state=content_->program(key).run(world.state,fuel,[&](auto k){return world.data.can_write_state(k);},&world.data.tags,ctx,caps);
 for(auto& [abc,old]:changed){
  auto& [a,b,d]=abc;if(relation(a,b,d)==old)continue;
  auto event=bindings(s.partner);event.insert_or_assign("activity",Value(s.id));event.insert_or_assign("actor",Value(a));event.insert_or_assign("target",Value(b));event.insert_or_assign("entity",Value(relation_entity(a,b)));event.insert_or_assign("dimension",Value(d));
  append_trace(world.dispatch("relationship.changed",std::move(event)));
 }
}
void LifeGame::travel(std::string_view id){
 if(busy())throw Error("busy");
 auto& r=content_->record("routes",id);if(location()!=str(r.at("from")))throw Error("route not reachable");
 world.positions[player]=std::nullopt;advance(num(r.at("minutes"),1,1440));
 auto to=str(r.at("to"));if(!can_enter(to))throw Error("destination unavailable");
 world.positions[player]=to;append_trace(world.dispatch("location.entered",{{"player",Value(player)},{"location",Value(to)}}));
}
void LifeGame::book(const Json& c){
 auto activity=str(c.at("activity")),partner=str(c.at("partner")),location=str(c.at("location"));
 auto t=num(c.at("tick"),tick()+1,tick()+10080);
 require_character(partner);
 if(busy()||appointments_.size()>=128||!can_enter(location)||world.data.characters.at(partner).world!=world.data.locations.at(location).world||
    !contains(available(partner,location,true),activity))throw Error("appointment unavailable");
 auto end=t+num(content_->record("activities",activity).at("minutes"))+30;
 for(auto& [id,p]:appointments_)if(!p.used&&t<p.tick+num(content_->record("activities",p.activity).at("minutes"))+30&&p.tick<end)throw Error("overlapping appointment");
 appointments_.emplace(std::to_string(++serial_),Appointment{activity,partner,location,t,false});
}
void LifeGame::start(std::string_view activity,std::string_view partner,Fuel& fuel){
 if(!contains(available(partner),activity))throw Error("activity unavailable");
 auto& a=content_->record("activities",activity);
 session_=LifeSession{"life.session."+std::to_string(++serial_),std::string(activity),std::string(partner),due(activity,partner),{},{},0};
 auto& s=*session_;
 for(auto& [d,spec]:content_->records("relationships")){relation_tags(s.partner,player,d);relation_tags(player,s.partner,d);}
 std::string kind;
 if(auto mini=a.get("minigame")){
  auto& m=content_->record("minigames",str(*mini));s.mini=MiniSession{0,m.at("variables").as<Json::Object>(),{}};kind="minigame";
 }else if(a.at("dialogue").is<std::nullptr_t>())kind="activity";
 else{s.node=str(content_->record("dialogues",str(a.at("dialogue"))).at("start"));kind="conversation";}
 world.start({s.id,kind,{player,s.partner},true},tag_list(a.at("tags")));
 if(a.get("on_start"))hook(get_key(activity,"on_start"),fuel);
 if((s.mini&&s.mini->result)||(!s.mini&&!s.node))complete(fuel);
 else if(!world.active.contains(s.id)&&!world.suspended.contains(s.id))session_.reset();
}
std::vector<std::string> LifeGame::choices()const{
 if(!session_||!world.active.contains(session_->id))return {};
 auto& s=*session_;auto& a=content_->record("activities",s.activity);
 if(s.mini){
  std::vector<std::string> result;for(auto& c:content_->record("minigames",str(a.at("minigame"))).at("choices").as<Json::Array>())result.push_back(str(c.at("id")));return result;
 }
 if(!s.node)return {};
 auto ctx=bindings(s.partner);ctx.emplace("activity",Value(s.id));
 return content_->dialogue(str(a.at("dialogue"))).available(*s.node,world.state,world.data.tags,ctx);
}
std::string LifeGame::dialogue_text()const{
 if(!session_)return {};
 auto& s=*session_;auto& a=content_->record("activities",s.activity);
 if(s.mini)return str(content_->record("minigames",str(a.at("minigame"))).at("prompt"));
 return s.node?content_->dialogue(str(a.at("dialogue"))).node(*s.node).text:std::string();
}
void LifeGame::choose(std::string_view choice,Fuel& fuel){
 if(!session_||!contains(choices(),choice))throw Error("choice unavailable");
 auto& s=*session_;auto& a=content_->record("activities",s.activity);
 if(s.mini){
  auto id=str(a.at("minigame"));auto& m=content_->record("minigames",id);++s.mini->round;
  hook(get_key(id,"mini."+std::string(choice)),fuel,{{"round",Value(s.mini->round)},{"choice",Value(std::string(choice))}});
  if(!s.mini->result&&s.mini->round>=num(m.at("rounds")))s.mini->result="timeout";
  if(s.mini->result)complete(fuel);else if(!world.active.contains(s.id)&&!world.suspended.contains(s.id))session_.reset();
  return;
 }
 auto node=*s.node;auto ctx=bindings(s.partner);ctx.emplace("activity",Value(s.id));Fuel dialogue_fuel;
 auto result=content_->dialogue(str(a.at("dialogue"))).choose(node,choice,world.state,world.data.tags,ctx,[&](auto k){return world.data.can_write_state(k);},dialogue_fuel);
 world.state=std::move(result.state);s.node=result.next;append_trace(world.dispatch("conversation.choice",std::move(ctx)));
 if(!s.node&&(world.active.contains(s.id)||world.suspended.contains(s.id)))world.finish(s.id);
 auto pair=node+"."+std::string(choice);
 if(auto es=a.get("choice_effects"))if(auto e=es->get(pair))effects(*e,s.partner);
 if(auto scripts=a.get("choice_scripts"))if(scripts->get(pair))hook(get_key(s.activity,"choice."+pair),fuel,{{"node",Value(node)},{"choice",Value(std::string(choice))}});
 if(!s.node)complete(fuel);
 else if(!world.active.contains(s.id)&&!world.suspended.contains(s.id))session_.reset();
}
void LifeGame::complete(Fuel& fuel){
 auto& s=*session_;auto& a=content_->record("activities",s.activity);
 script::ScriptContext extra;
 if(s.mini){if(!s.mini->result)throw Error("unfinished minigame");extra={{"result",Value(*s.mini->result)},{"round",Value(s.mini->round)}};}
 effects(a.at("effects"),s.partner);if(a.get("on_complete"))hook(get_key(s.activity,"on_complete"),fuel,extra);
 if(s.mini)last_minigame_=Json(Json::Object{{"id",a.at("minigame")},{"result",Json(*s.mini->result)},{"round",Json(s.mini->round)},{"vars",Json(s.mini->vars)}});
 if(world.active.contains(s.id)||world.suspended.contains(s.id))world.finish(s.id);
 if(s.booking)appointments_.at(*s.booking).used=true;
 auto finished=std::move(s);session_.reset();advance(num(a.at("minutes"),1,720));
 script::ScriptContext c{{"player",Value(player)},{"partner",Value(finished.partner)},{"activity",Value(finished.activity)}};
 if(finished.mini){auto event=c;event.emplace("minigame",Value(str(a.at("minigame"))));event.emplace("result",Value(*finished.mini->result));event.emplace("round",Value(finished.mini->round));append_trace(world.dispatch("minigame.completed",std::move(event)));}
 append_trace(world.dispatch("activity.completed",std::move(c)));
}
void LifeGame::resolve(){
 std::vector<std::string> ids;for(auto& [id,a]:world.active)if(id.starts_with("runtime.activity.")&&contains(a.participants,player))ids.push_back(id);
 if(ids.size()!=1)throw Error("no interruption");
 world.finish(ids[0]);if(session_&&world.suspended.contains(session_->id))world.resume(session_->id);
}
Json LifeGame::calendar()const{
 Json::Array out;
 for(auto& [id,p]:appointments_){
  auto status=p.used?"completed":tick()<p.tick?"upcoming":tick()<p.tick+30?"due":"missed";
  out.emplace_back(Json::Object{{"id",Json(id)},{"activity",Json(p.activity)},{"partner",Json(p.partner)},{"location",Json(p.location)},{"tick",Json(p.tick)},{"used",Json(p.used)},{"status",Json(status)}});
 }
 return Json(std::move(out));
}
Json LifeGame::snapshot()const{
 Json::Array stats,rels,items;
 for(auto& [k,v]:values_)stats.emplace_back(Json::Array{Json(k.first),Json(k.second),v});
 for(auto& [k,v]:relations_){auto& [a,b,d]=k;rels.emplace_back(Json::Array{Json(a),Json(b),Json(d),Json(v)});}
 for(auto& [k,v]:items_)items.emplace_back(Json::Array{Json(k.first),Json(k.second),Json(v)});
 Json::Object positions,state;
 for(auto& [k,v]:world.positions)positions.emplace(k,optional_json(v));
 for(auto& [k,v]:world.state)state.emplace(k,Json(v));
 std::vector<std::string> active,suspended;for(auto& [k,v]:world.active)active.push_back(k);for(auto& [k,v]:world.suspended)suspended.push_back(k);
 Json sess;if(session_){auto& s=*session_;Json::Object o{{"id",Json(s.id)},{"activity",Json(s.activity)},{"partner",Json(s.partner)},{"node",optional_json(s.node)},{"booking",optional_json(s.booking)},{"draws",Json(static_cast<std::int64_t>(s.draws))}};
  if(s.mini)o.emplace("mini",Json(Json::Object{{"round",Json(s.mini->round)},{"vars",Json(s.mini->vars)},{"result",optional_json(s.mini->result)}}));
  sess=Json(std::move(o));
 }
 return Json(Json::Object{{"tick",Json(tick())},{"player",Json(player)},{"location",optional_json(location())},{"positions",Json(std::move(positions))},{"state",Json(std::move(state))},
  {"stats",Json(std::move(stats))},{"relationships",Json(std::move(rels))},{"items",Json(std::move(items))},{"calendar",calendar()},{"session",std::move(sess)},
  {"choices",strings(choices())},{"dialogue",Json(dialogue_text())},{"active",strings(active)},{"suspended",strings(suspended)},{"last_minigame",last_minigame_},{"trace",Json(trace_)}});
}
bool LifeGame::condition(const Json& c)const{return evaluate_condition(c,world.data.tags,world.state,{{"player",player}});}
void LifeGame::update_quests(){
 for(auto& [id,q]:content_->records("quests")){
  if(!quest_visible_.contains(id)&&(!q.get("visible_if")||condition(q.at("visible_if"))))quest_visible_.insert(id);
  if(!quest_visible_.contains(id))continue;
  std::size_t i=0;for(auto& o:q.at("objectives").as<Json::Array>()){
   StatePair key{id,std::to_string(i++)};if(!quest_progress_.contains(key)&&condition(o.at("condition")))quest_progress_.insert(std::move(key));
  }
 }
}
void LifeGame::history_line(std::string kind,std::string speaker,std::string line){
 if(line.empty())return;
 if(history_.size()>=64)history_.erase(history_.begin());
 history_.emplace_back(Json::Object{{"kind",Json(std::move(kind))},{"speaker",Json(std::move(speaker))},{"text",Json(std::move(line))},{"tick",Json(tick())}});
}
Json LifeGame::diagnostics(std::string_view entity)const{
 require_id(entity);auto metadata=world.data.tags.describe(entity);
 return Json(Json::Object{{"entity",Json(std::string(entity))},{"owner",Json(world.data.owner_of(entity))},{"tag_info",std::move(metadata)},{"scenario",Json(start_id_)},{"state",snapshot()}});
}
void LifeGame::panel_action(const Json& command,Fuel& fuel){
 fields(command,{"op","panel","control"},{"input"});if(busy())throw Error("panel controls unavailable during activity");
 auto id=str(command.at("panel")),cid=str(command.at("control"));auto& panel=content_->record("panels",id);
 if(panel.get("visible_if")&&!condition(panel.at("visible_if")))throw Error("panel not visible");
 auto controls=panel.get("controls");if(!controls)throw Error("no panel controls");
 for(auto& c:controls->as<Json::Array>())if(str(c.at("id"))==cid){
  if(c.get("enabled_if")&&!condition(c.at("enabled_if")))throw Error("panel control disabled");
  auto kind=str(c.at("kind"));auto input=command.get("input");Value value(false);
  if(kind=="button"){if(input)throw Error("unexpected panel input");}
  else {
   if(!input)throw Error("missing panel input");
   if(kind=="int")value=Value(num(*input,num(c.at("min")),num(c.at("max"))));
   else if(kind=="select"){auto& options=c.at("options").as<Json::Array>();if(std::find(options.begin(),options.end(),*input)==options.end())throw Error("invalid panel selection");value=Value(str(*input));}
   else {auto& v=str(*input);if(script::unicode_length(v)>static_cast<std::size_t>(num(c.at("max_length"))))throw Error("panel input length");value=Value(v);}
  }
  script::ScriptContext ctx{{"player",Value(player)},{"panel",Value(id)},{"control",Value(cid)},{"input",value}};
  world.state=content_->program(get_key(id,"control."+cid)).run(world.state,fuel,[&](auto k){return world.data.can_write_state(k);},&world.data.tags,ctx);
  // Raw player text is not propagated to world rule traces.
  ctx.erase("input");append_trace(world.dispatch("panel.action",std::move(ctx)));return;
 }
 throw Error("unknown panel control");
}
void LifeGame::encounters(std::string_view op,std::int64_t previous_tick,Fuel& fuel){
 if(content_->records("encounters").empty())return;
 std::size_t remaining=8192,fired=0;
 for(auto& [id,s]:content_->records("encounters")){
  if(fired>=8||remaining==0)break;
  auto trigger=str(s.at("trigger"));bool conversation=trigger=="conversation";
  if(conversation?(!session_||!session_->node||!world.active.contains(session_->id)||(op!="start"&&op!="choose")):tick()<=previous_tick)continue;
  auto due=encounter_due_.find(id);if(due!=encounter_due_.end()&&tick()<due->second)continue;
  auto selector=read_selector(s.at("location"));auto actor_tags=tag_list(s.at("actor_tags")),target_tags=tag_list(s.at("target_tags"));
  bool matched=false;auto positions=world.positions;
  for(auto& [actor,loc]:positions){
   if(remaining==0||matched)break;
   if(!loc||world.busy(actor)||!world.data.tags.matches(actor,{actor_tags,{},{},false})||(selector.location&&selector.location!=loc)||!world.data.tags.matches(*loc,selector.query))continue;
   if(conversation&&(actor==player||actor==session_->partner||loc!=location()))continue;
   for(auto& [target,target_loc]:positions){
    if(remaining==0)break;
    --remaining;
    if(actor==target||target_loc!=loc||!world.data.tags.matches(target,{target_tags,{},{},false}))continue;
    if(conversation?(target!=player&&target!=session_->partner):world.busy(target))continue;
    script::ScriptContext ctx{{"player",Value(player)},{"actor",Value(actor)},{"target",Value(target)},{"location",Value(*loc)},{"encounter",Value(id)},{"relationship",Value(relation_entity(actor,target))}};
    if(conversation){ctx.emplace("activity",Value(session_->id));ctx.emplace("partner",Value(session_->partner));}
    if(auto c=s.get("condition");c&&!evaluate_condition(*c,world.data.tags,world.state,condition_context(ctx)))continue;
    encounter_due_[id]=tick()+num(s.at("cooldown"));++fired;matched=true;
    for(auto& e:s.at("relationship_effects").as<Json::Array>()){
     auto d=str(e.at("id"));auto old=relation(actor,target,d),v=set_relation(actor,target,d,old+num(e.at("delta")));
     if(v!=old){auto rctx=ctx;rctx.emplace("dimension",Value(d));rctx.emplace("entity",Value(relation_entity(actor,target)));append_trace(world.dispatch("relationship.changed",std::move(rctx)));}
    }
    if(s.get("script"))world.state=content_->program(get_key(id,"encounter")).run(world.state,fuel,[&](auto k){return world.data.can_write_state(k);},&world.data.tags,ctx);
    append_trace(world.dispatch("encounter.occurred",ctx));
    if(encounter_log_.size()>=32)encounter_log_.erase(encounter_log_.begin());
    encounter_log_.emplace_back(Json::Object{{"id",Json(id)},{"name",s.at("name")},{"actor",Json(actor)},{"target",Json(target)},{"location",Json(*loc)},{"tick",Json(tick())}});
    // Rules may interrupt or cancel the player session. Do not retain a stale handle.
    if(session_&&!world.active.contains(session_->id)&&!world.suspended.contains(session_->id))session_.reset();
    break;
   }
  }
 }
}
Json LifeGame::player_view()const{
 std::map<std::string,const Json*,std::less<>> presentation;
 for(auto& [id,row]:content_->records("presentation"))presentation.emplace(str(row.at("entity")),&row);
 auto name=[&](const std::string& id){auto found=presentation.find(id);return found==presentation.end()?id:str(found->second->at("name"));};
 auto color=[&](const std::string& id){auto found=presentation.find(id);return found==presentation.end()||!found->second->get("color")?std::string("#39465d"):str(found->second->at("color"));};
 auto image=[&](const std::string& id,std::string_view role){
  auto found=presentation.find(id);if(found==presentation.end())return std::string();
  auto* asset=found->second->get(role);
  if(role=="portrait")if(auto expressions=found->second->get("expressions"))for(auto tag:{"ANGRY","HAPPY","EMBARRASSED","TIRED"}){
   std::string key(tag);for(auto& c:key)c=static_cast<char>(c-'A'+'a');
   if(world.data.tags.matches(id,{{tag},{},{},false}))if(auto expression=expressions->get(key)){asset=expression;break;}
  }
  return asset?"mods/"+world.data.owner_of(id)+"/"+str(*asset):std::string();
 };
 Json::Array actions,stats,people,contacts,destinations,appointments;
 auto add=[&](std::string label,Json::Object command){if(actions.size()<128)actions.emplace_back(Json::Object{{"label",Json(std::move(label))},{"command",Json(std::move(command))}});};
 auto current=location().value_or("");auto speaker=session_?session_->partner:std::string();
 if(session_){
  const auto& s=*session_;auto& a=content_->record("activities",s.activity);
  for(auto& choice:choices()){
   auto caption=choice;
   if(s.mini){for(auto& c:content_->record("minigames",str(a.at("minigame"))).at("choices").as<Json::Array>())if(str(c.at("id"))==choice)caption=str(c.at("text"));}
   else if(s.node){for(auto& c:content_->dialogue(str(a.at("dialogue"))).node(*s.node).choices)if(c.id==choice)caption=c.text;}
   add(caption,{{"op",Json("choose")},{"choice",Json(choice)}});
  }
 }
 for(auto& [id,a]:world.active)if(id.starts_with("runtime.activity.")&&contains(a.participants,player)){add("Resolve interruption",{{"op",Json("resolve")}});break;}
 if(!busy()){
  add("Wait 30 minutes",{{"op",Json("wait")},{"minutes",Json(std::int64_t(30))}});
  std::vector<std::string> reachable{current};
  for(auto& [id,r]:content_->records("routes"))if(str(r.at("from"))==current){
   auto to=str(r.at("to"));auto allowed=can_enter(to);
   if(destinations.size()<128)destinations.emplace_back(Json::Object{{"id",Json(to)},{"name",Json(name(to))},{"minutes",r.at("minutes")},{"available",Json(allowed)}});
   if(allowed)add("Travel to "+name(to)+" ("+std::to_string(r.at("minutes").as<std::int64_t>())+"m)",{{"op",Json("travel")},{"route",Json(id)}});
   if(allowed&&reachable.size()<16)reachable.push_back(to);
  }
  auto nearby=world.nearby(player);
  for(std::size_t i=0;i<nearby.size()&&i<16&&actions.size()<128;++i){
   auto& partner=nearby[i];people.emplace_back(name(partner));
   for(auto& id:available(partner))add(name(partner)+": "+str(content_->record("activities",id).at("name")),{{"op",Json("start")},{"activity",Json(id)},{"partner",Json(partner)}});
   for(auto& loc:reachable)if(can_enter(loc)&&actions.size()<128)for(auto& activity:available(partner,loc,true)){
    auto& a=content_->record("activities",activity);if(!a.at("appointment_only").as<bool>())continue;
    add("Book "+str(a.at("name"))+" with "+name(partner)+" at "+name(loc)+" (+4h)",{{"op",Json("book")},{"activity",Json(activity)},{"partner",Json(partner)},{"location",Json(loc)},{"tick",Json(tick()+240)}});
   }
  }
 }
 // Known contact cards include nearby people, the current partner and
 // relationships already recorded in the game. Avoid a global roster dump.
 std::set<std::string,std::less<>> known;auto nearby=world.nearby(player);
 for(auto& id:nearby)if(known.size()<64)known.insert(id);
 if(!speaker.empty()&&speaker!=player)known.insert(speaker);
 for(auto& [key,value]:relations_){auto& [actor,target,dimension]=key;
  if(known.size()<64&&actor==player)known.insert(target);
  if(known.size()<64&&target==player)known.insert(actor);
 }
 for(auto& id:known){
  if(id==player)continue;
  Json::Array dimensions;
  for(auto& [key,row]:content_->records("relationships")){
   if(dimensions.size()>=16)break;
   dimensions.emplace_back(Json::Object{{"id",Json(key)},{"name",row.at("name")},{"min",row.at("min")},{"max",row.at("max")},{"toward_player",Json(relation(id,player,key))},{"from_player",Json(relation(player,id,key))}});
  }
  contacts.emplace_back(Json::Object{{"id",Json(id)},{"name",Json(name(id))},{"nearby",Json(contains(nearby,id))},{"relationships",Json(std::move(dimensions))}});
 }
 auto schedule=calendar();for(auto& row:schedule.as<Json::Array>()){
  auto fields=row.as<Json::Object>();fields.emplace("partner_name",Json(name(str(row.at("partner")))));fields.emplace("location_name",Json(name(str(row.at("location")))));fields.emplace("activity_name",content_->record("activities",str(row.at("activity"))).at("name"));appointments.emplace_back(std::move(fields));
 }
 for(auto& [id,s]:content_->records("stats"))stats.emplace_back(Json::Object{{"name",s.at("name")},{"value",stat(player,id)}});
 for(auto& [id,s]:content_->records("items"))if(auto count=item_count(player,id);count)stats.emplace_back(Json::Object{{"name",s.at("name")},{"value",Json(count)}});
 Json::Array quests,panels,history=history_;
 for(auto& row:history){auto o=row.as<Json::Object>();o["speaker"]=Json(name(str(o.at("speaker"))));row=Json(std::move(o));}
 for(auto& [id,q]:content_->records("quests"))if(quest_visible_.contains(id)){
  Json::Array objectives;bool completed=true;std::size_t i=0;
  for(auto& o:q.at("objectives").as<Json::Array>()){bool done=quest_progress_.contains({id,std::to_string(i++)});completed=completed&&done;objectives.emplace_back(Json::Object{{"text",o.at("text")},{"completed",Json(done)}});}
  quests.emplace_back(Json::Object{{"id",Json(id)},{"name",q.at("name")},{"description",q.at("description")},{"objectives",Json(std::move(objectives))},{"completed",Json(completed)}});
 }
 for(auto& [id,p]:content_->records("panels"))if(!p.get("visible_if")||condition(p.at("visible_if"))){
  Json::Array rows;
  for(auto& r:p.at("rows").as<Json::Array>()){
   auto kind=str(r.at("kind"));Json v;
   if(kind=="text")v=r.at("value");
   else if(kind=="state"){auto it=world.state.find(str(r.at("key")));v=Json(it==world.state.end()?std::int64_t(0):it->second);}
   else if(kind=="stat")v=stat(player,str(r.at("id")));
   else v=Json(item_count(player,str(r.at("id"))));
   rows.emplace_back(Json::Object{{"label",r.at("label")},{"value",std::move(v)}});
  }
  Json::Array controls;
  if(auto cs=p.get("controls"))for(auto& c:cs->as<Json::Array>()){
   auto view=c.as<Json::Object>();view.erase("script");view.erase("enabled_if");view.emplace("enabled",Json(!busy()&&(!c.get("enabled_if")||condition(c.at("enabled_if")))));controls.emplace_back(std::move(view));
  }
  Json::Object entry{{"id",Json(id)},{"name",p.at("name")},{"rows",Json(std::move(rows))}};
  if(p.get("controls"))entry.emplace("controls",Json(std::move(controls)));
  panels.emplace_back(std::move(entry));
 }
 Json::Array network,events=encounter_log_;
 for(auto& [key,v]:relations_){
  auto& [actor,target,dimension]=key;if(network.size()>=128)break;
  auto& spec=content_->record("relationships",dimension);
  network.emplace_back(Json::Object{{"actor",Json(actor)},{"target",Json(target)},{"actor_name",Json(name(actor))},{"target_name",Json(name(target))},{"dimension",Json(dimension)},{"name",spec.at("name")},{"value",Json(v)},{"entity",Json(relation_entity(actor,target))}});
 }
 for(auto& event:events){auto row=event.as<Json::Object>();row.emplace("actor_name",Json(name(str(row.at("actor")))));row.emplace("target_name",Json(name(str(row.at("target")))));row.emplace("location_name",Json(name(str(row.at("location")))));event=Json(std::move(row));}
 return Json(Json::Object{{"network",Json(std::move(network))},{"encounters",Json(std::move(events))},{"history",Json(std::move(history))},{"quests",Json(std::move(quests))},{"panels",Json(std::move(panels))},{"location",Json(name(current))},{"speaker",Json(name(speaker))},{"color",Json(color(current))},{"background",Json(image(current,"background"))},{"portrait",Json(image(speaker,"portrait"))},{"ambience",Json(image(current,"ambience"))},{"actions",Json(std::move(actions))},{"people",Json(std::move(people))},{"contacts",Json(std::move(contacts))},{"destinations",Json(std::move(destinations))},{"appointments",Json(std::move(appointments))},{"stats",Json(std::move(stats))},{"state",snapshot()}});
}
void LifeGame::execute(const Json& c,Fuel& fuel){
 auto op=str(c.at("op"));
 if(op=="travel"){fields(c,{"op","route"});travel(str(c.at("route")));}
 else if(op=="wait"){fields(c,{"op","minutes"});if(busy())throw Error("busy");advance(num(c.at("minutes"),1,10080));}
 else if(op=="book"){fields(c,{"op","activity","partner","location","tick"});book(c);}
 else if(op=="start"){fields(c,{"op","activity","partner"});start(str(c.at("activity")),str(c.at("partner")),fuel);}
 else if(op=="choose"){fields(c,{"op","choice"});choose(str(c.at("choice")),fuel);}
 else if(op=="resolve"){fields(c,{"op"});resolve();}
 else if(op=="panel")panel_action(c,fuel);
 else throw Error("unknown game command");
}
void LifeGame::enable_vault(const Json::Object& data){
 if(!journal_.empty()||vault_data_)throw Error("vault authorization belongs to a fresh session");
 vault_data_=validate_vault(data);vault_initial_=vault_data_;
}
const Trace& LifeGame::command(const Json& c){
 if(journal_.size()>=1024||dump_json(c).size()>16384)throw Error("command journal budget");
 auto w=*this;w.trace_.clear();Fuel fuel;
 try{
  auto op=str(c.at("op"));
  if(op=="choose"&&session_){
   auto choice=str(c.at("choice"));auto caption=choice;auto& s=*session_;auto& a=content_->record("activities",s.activity);
   if(s.mini){for(auto& row:content_->record("minigames",str(a.at("minigame"))).at("choices").as<Json::Array>())if(str(row.at("id"))==choice)caption=str(row.at("text"));}
   else if(s.node){for(auto& row:content_->dialogue(str(a.at("dialogue"))).node(*s.node).choices)if(row.id==choice)caption=row.text;}
   w.history_line("choice",player,caption);
  }
  w.execute(c,fuel);
  w.encounters(op,tick(),fuel);
  if(w.session_&&(op=="start"||op=="choose"))w.history_line("line",w.session_->partner,w.dialogue_text());
  w.update_quests();
 }catch(const std::exception& e){
  std::string where="scenario "+start_id_+" tick "+std::to_string(tick());
  if(session_)where+=" activity "+session_->activity+" node "+session_->node.value_or("-");
  throw Error(where+": "+e.what());
 }
 w.journal_.push_back(c);*this=std::move(w);return trace_;
}
}
