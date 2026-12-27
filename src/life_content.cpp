#include "dating/life.hpp"
#include <algorithm>

namespace dating {
namespace {
constexpr auto lim=script::integer_limit;
const std::string& str(const Json& v){return v.as<std::string>();}
std::int64_t num(const Json& v,std::int64_t lo=-lim,std::int64_t hi=lim){return bounded_integer(v,lo,hi);}
void text(const Json& j,std::size_t max=512){auto& s=str(j);if(s.empty()||script::unicode_length(s)>max)throw Error("life text budget");}
void id(const Json& j){require_id(str(j));}
bool includes(const Json::Array& a,const Json& j){return std::find(a.begin(),a.end(),j)!=a.end();}
void asset(const Json& j,std::string_view suffix=".png"){auto& s=str(j);if(!s.starts_with("assets/")||!s.ends_with(suffix)||!valid_doc_name(s.substr(0,s.size()-4)+".json"))throw Error("presentation asset path");}
void role(const Json& j){auto& s=str(j);if(s!="player"&&s!="partner")throw Error("life role");}
}
Selector read_selector(const Json& j){
 fields(j,{},{"location","all_tags","any_tags","exclude_tags","allow_all"});Selector s;
 if(auto p=j.get("location")){id(*p);s.location=str(*p);}
 if(auto p=j.get("all_tags"))s.query.all=tag_list(*p);
 if(auto p=j.get("any_tags"))s.query.any=tag_list(*p);
 if(auto p=j.get("exclude_tags"))s.query.exclude=tag_list(*p);
 if(auto p=j.get("allow_all"))s.query.allow_all=p->as<bool>();
 if(!s.location&&s.query.all.empty()&&s.query.any.empty()&&!s.query.allow_all)throw Error("empty life selector");
 return s;
}
Json stat_value(const Json& spec,const Json& v){
 auto& t=str(spec.at("type"));
 if(t=="int"){num(v,num(spec.at("min")),num(spec.at("max")));return v;}
 if(t=="bool"&&v.is<bool>())return v;
 if(t=="enum"&&v.is<std::string>()&&includes(spec.at("values").as<Json::Array>(),v))return v;
 if(t=="string"&&v.is<std::string>()&&script::unicode_length(str(v))<=256)return v;
 throw Error("life stat type");
}
const RecordMap& LifeContent::records(std::string_view group)const{
 auto i=records_.find(group);if(i==records_.end())throw Error("unknown life group");return i->second;
}
const Json& LifeContent::record(std::string_view group,std::string_view id)const{
 auto& records=LifeContent::records(group);auto it=records.find(id);if(it==records.end())throw Error("unknown life record: "+std::string(id));return it->second;
}
const std::string& LifeContent::owner(std::string_view id)const{
 auto it=owners_.find(id);if(it==owners_.end())throw Error("unknown life owner");return it->second;
}
const Dialogue& LifeContent::dialogue(std::string_view id)const{
 auto it=dialogues_.find(id);if(it==dialogues_.end())throw Error("unknown life dialogue");return it->second;
}
std::string LifeContent::program_key(std::string_view id,std::string_view hook){return std::string(id)+"|"+std::string(hook);}
const script::Program& LifeContent::program(std::string_view key)const{
 auto i=programs_.find(key);if(i==programs_.end())throw Error("unknown life script");return i->second;
}
LifeContent::LifeContent(const RuntimeWorld& w,const LifeDocuments& docs){
 for(auto& group:life_groups)records_[group];
 for(auto& [owner,doc]:docs){
  if(w.data.owner_of(owner+".placeholder")!=owner)throw Error("unknown life owner");
  for(auto& [group,list]:doc){
   if(!records_.contains(group))throw Error("unknown life group");
   auto& dest=records_[group];
   for(auto& r:bounded_array(list,256)){
    auto rid=str(r.at("id"));require_id(rid);
    if(w.data.owner_of(rid)!=owner||!owners_.emplace(rid,owner).second||dest.size()>=512)throw Error("life record owner/duplicate/budget");
    dest.emplace(rid,r);
   }
  }
 }
 for(auto& [id,s]:records("stats")){
  auto& t=str(s.at("type"));text(s.at("name"));
  if(t=="int"){
   fields(s,{"id","name","type","default","min","max"});auto lo=num(s.at("min"));num(s.at("max"),lo,lim);
  }else if(t=="enum"){
   fields(s,{"id","name","type","default","values"});std::set<std::string> seen;
   for(auto& v:bounded_array(s.at("values"),64)){text(v,64);if(!seen.insert(str(v)).second)throw Error("duplicate enum value");}
   if(seen.empty())throw Error("empty enum");
  }else if(t=="string"||t=="bool")fields(s,{"id","name","type","default"});else throw Error("stat type");
  stat_value(s,s.at("default"));
 }
 for(auto& [id,s]:records("relationships")){
  fields(s,{"id","name","min","max","default","tags"});text(s.at("name"));auto lo=num(s.at("min")),hi=num(s.at("max"),lo,lim);num(s.at("default"),lo,hi);
  for(auto& r:bounded_array(s.at("tags"),32)){fields(r,{"min","tag"});num(r.at("min"),lo,hi);require_tag(str(r.at("tag")));}
 }
 for(auto& [id,s]:records("items")){
  fields(s,{"id","name","max_stack","tags"},{"description"});text(s.at("name"));num(s.at("max_stack"),1,lim);tag_list(s.at("tags"));if(auto p=s.get("description"))text(*p,4096);
 }
 std::set<StateTriple> seeds;
 for(auto& [id,s]:records("relationship_seeds")){
  fields(s,{"id","actor","target","dimension","value"});auto a=str(s.at("actor")),b=str(s.at("target")),d=str(s.at("dimension"));
  if(a==b||!w.data.characters.contains(a)||!w.data.characters.contains(b)||!seeds.emplace(a,b,d).second)throw Error("relationship seed references or duplicate");
  auto& spec=record("relationships",d);num(s.at("value"),num(spec.at("min")),num(spec.at("max")));
 }
 if(records("encounters").size()>64)throw Error("encounter count budget");
 for(auto& [id,s]:records("encounters")){
  fields(s,{"id","name","trigger","location","actor_tags","target_tags","cooldown","relationship_effects"},{"condition","script"});text(s.at("name"));
  auto trigger=str(s.at("trigger"));if(trigger!="time"&&trigger!="conversation")throw Error("encounter trigger");
  read_selector(s.at("location"));if(tag_list(s.at("actor_tags")).empty()||tag_list(s.at("target_tags")).empty())throw Error("encounter needs explicit character tags");
  num(s.at("cooldown"),1,10080);if(auto p=s.get("condition"))validate_condition(*p);
  std::set<std::string> dims;for(auto& e:bounded_array(s.at("relationship_effects"),4)){
   fields(e,{"id","delta"});auto d=str(e.at("id"));record("relationships",d);if(!dims.insert(d).second)throw Error("duplicate encounter dimension");num(e.at("delta"));
  }
  if(auto p=s.get("script"))programs_.emplace(program_key(id,"encounter"),script::Program(str(*p)));
 }
 for(auto group:{"quests","panels"})if(records(group).size()>64)throw Error("journal/panel count budget");
 for(auto& [id,s]:records("quests")){
  fields(s,{"id","name","description","objectives"},{"visible_if"});text(s.at("name"));text(s.at("description"),1024);
  if(auto p=s.get("visible_if"))validate_condition(*p);
  auto& objectives=bounded_array(s.at("objectives"),8);if(objectives.empty())throw Error("empty quest");
  for(auto& o:objectives){fields(o,{"text","condition"});text(o.at("text"));validate_condition(o.at("condition"));}
 }
 for(auto& [id,s]:records("panels")){
  fields(s,{"id","name","rows"},{"visible_if","controls"});text(s.at("name"));
  if(auto p=s.get("visible_if"))validate_condition(*p);
  auto& rows=bounded_array(s.at("rows"),12);
  auto controls=s.get("controls");if(rows.empty()&&(!controls||controls->as<Json::Array>().empty()))throw Error("empty panel");
  std::set<std::string> ids;
  if(controls)for(auto& c:bounded_array(*controls,8)){
   fields(c,{"id","label","kind","script"},{"min","max","options","max_length","enabled_if"});auto cid=str(c.at("id"));require_id(cid);
   if(!ids.insert(cid).second)throw Error("duplicate panel control");
   text(c.at("label"));auto kind=str(c.at("kind"));
   if(kind=="button"){if(c.get("min")||c.get("max")||c.get("options")||c.get("max_length"))throw Error("button input fields");}
   else if(kind=="int"){if(c.get("options")||c.get("max_length"))throw Error("integer input fields");num(c.at("max"),num(c.at("min")),lim);}
   else if(kind=="select"){if(c.get("min")||c.get("max")||c.get("max_length"))throw Error("select input fields");std::set<std::string> opts;for(auto& o:bounded_array(c.at("options"),16)){text(o,128);if(!opts.insert(str(o)).second)throw Error("duplicate select option");}if(opts.empty())throw Error("empty select");}
   else if(kind=="text"){if(c.get("min")||c.get("max")||c.get("options"))throw Error("text input fields");num(c.at("max_length"),1,256);}
   else throw Error("panel control kind");
   if(auto p=c.get("enabled_if"))validate_condition(*p);
   programs_.emplace(program_key(id,"control."+cid),script::Program(str(c.at("script"))));
  }
  for(auto& r:rows){
   text(r.at("label"));auto kind=str(r.at("kind"));
   if(kind=="text"){fields(r,{"label","kind","value"});text(r.at("value"),1024);}
   else if(kind=="state"){fields(r,{"label","kind","key"});if(!w.data.can_write_state(str(r.at("key"))))throw Error("unknown panel state namespace");}
   else if(kind=="stat"||kind=="item"){fields(r,{"label","kind","id"});record(kind=="stat"?"stats":"items",str(r.at("id")));}
   else throw Error("panel row kind");
  }
 }
 for(auto& [id,s]:records("exports")){
  fields(s,{"id","source"});programs_.emplace(program_key(id,"export"),script::Program(str(s.at("source")),script::Mode::pure));
 }
 for(auto& [id,s]:records("minigames")){
  fields(s,{"id","name","prompt","rounds","variables","choices"});text(s.at("name"));text(s.at("prompt"),4096);num(s.at("rounds"),1,32);
  auto& vars=s.at("variables").as<Json::Object>();if(vars.size()>32)throw Error("minigame variable budget");
  for(auto& [k,v]:vars)if(!script::valid_name(k)||!script::Value::from_json(v).scalar())throw Error("minigame variable");
  std::set<std::string> seen;
  for(auto& c:bounded_array(s.at("choices"),16)){
   fields(c,{"id","text","script"});auto cid=str(c.at("id"));require_id(cid);text(c.at("text"));
   if(!seen.insert(cid).second)throw Error("duplicate minigame choice");
   programs_.emplace(program_key(id,"mini."+cid),script::Program(str(c.at("script")),script::Mode::life));
  }
  if(seen.empty())throw Error("empty minigame");
 }
 for(auto& [id,s]:records("routes")){
  fields(s,{"id","from","to","minutes"});num(s.at("minutes"),1,1440);
  auto a=w.data.locations.find(str(s.at("from"))),b=w.data.locations.find(str(s.at("to")));
  if(a==w.data.locations.end()||b==w.data.locations.end()||a==b||a->second.world!=b->second.world)throw Error("route endpoints");
 }
 for(auto& [id,s]:records("dialogues")){
  fields(s,{"id","start","nodes"});
  auto [it,ok]=dialogues_.emplace(id,Dialogue(s.at("nodes"),[&](auto k){return w.data.can_write_state(k);}));
  (void)ok;(void)it->second.node(str(s.at("start")));
 }
 for(auto& [id,s]:records("activities")){
  fields(s,{"id","name","minutes","location","partner_tags","requires","effects","dialogue","appointment_only","tags"},{"choice_effects","choice_scripts","on_start","on_complete","minigame"});
  text(s.at("name"));num(s.at("minutes"),1,720);read_selector(s.at("location"));s.at("appointment_only").as<bool>();tag_list(s.at("partner_tags"));tag_list(s.at("tags"));
  const Json* dialog=nullptr;
  if(!s.at("dialogue").is<std::nullptr_t>()){
   auto d=str(s.at("dialogue"));dialog=&record("dialogues",d);if(owner(d)!=owner(id))throw Error("activity dialogue owner");
  }
  if(auto mini=s.get("minigame")){auto m=str(*mini);record("minigames",m);if(dialog||owner(m)!=owner(id))throw Error("activity minigame conflict/owner");}
  for(auto k:{"on_start","on_complete"})if(auto p=s.get(k))programs_.emplace(program_key(id,k),script::Program(str(*p),script::Mode::life));
  auto check=[&](const Json& e,bool requirement){
   auto kind=str(e.at("kind")),op=str(e.at("op"));bool rel=kind=="relationship",item=kind=="item";
   if(kind!="stat"&&!rel&&!item)throw Error("life effect kind");
   if(rel){fields(e,{"kind","id","actor","target","op","value"});role(e.at("target"));if(e.at("target")==e.at("actor"))throw Error("self relationship effect");}
   else fields(e,{"kind","id","actor","op","value"});
   role(e.at("actor"));auto& spec=record(rel?"relationships":item?"items":"stats",str(e.at("id")));
   bool numeric=rel||item||str(spec.at("type"))=="int";
   if(requirement){
    if(op!="eq"&&op!="ge"&&op!="le")throw Error("life requirement op");
    if(op!="eq"&&!numeric)throw Error("life requirement type");
   }else if((op!="set"&&op!="add")||(op=="add"&&!numeric))throw Error("life effect op/type");
   if(op=="add")num(e.at("value"));
   else if(rel)num(e.at("value"),num(spec.at("min")),num(spec.at("max")));
   else if(item)num(e.at("value"),0,num(spec.at("max_stack")));
   else stat_value(spec,e.at("value"));
  };
  for(auto& e:bounded_array(s.at("requires"),32))check(e,true);
  for(auto& e:bounded_array(s.at("effects"),32))check(e,false);
  std::set<std::string> keys;
  if(dialog)for(auto& n:dialog->at("nodes").as<Json::Array>())for(auto& c:n.at("choices").as<Json::Array>())if(!keys.insert(str(n.at("id"))+"."+str(c.at("id"))).second)throw Error("ambiguous choice key");
  if(auto p=s.get("choice_effects")){
   auto& es=p->as<Json::Object>();if(es.size()>128)throw Error("choice effect budget");
   for(auto& [k,v]:es){if(!keys.contains(k))throw Error("unknown choice effect");for(auto& e:bounded_array(v,16))check(e,false);}
  }
  if(auto p=s.get("choice_scripts")){
   auto& scripts=p->as<Json::Object>();if(scripts.size()>128)throw Error("choice script budget");
   for(auto& [k,v]:scripts){if(!keys.contains(k))throw Error("unknown choice script");programs_.emplace(program_key(id,"choice."+k),script::Program(str(v),script::Mode::life));}
  }
 }
 std::set<std::string> presented;
 for(auto& [id,s]:records("presentation")){
  fields(s,{"id","entity","name"},{"portrait","background","expressions","color","ambience"});text(s.at("name"));
  auto entity=str(s.at("entity"));
  if(!w.data.tags.contains(entity)||w.data.owner_of(entity)!=owner(id)||!presented.insert(entity).second)throw Error("presentation owner or duplicate");
  for(auto k:{"portrait","background"})if(auto p=s.get(k))asset(*p);
  if(auto p=s.get("ambience"))asset(*p,".wav");
  if(auto p=s.get("expressions")){
   auto& expr=p->as<Json::Object>();if(expr.size()>32)throw Error("expression budget");
   for(auto& [k,v]:expr){require_id(k);asset(v);}
  }
  if(auto p=s.get("color")){
   auto& c=str(*p);if(c.size()!=7||c[0]!='#'||!std::all_of(c.begin()+1,c.end(),[](char x){return (x>='0'&&x<='9')||(x>='a'&&x<='f')||(x>='A'&&x<='F');}))throw Error("presentation color");
  }
 }
 for(auto& [id,s]:records("starts")){
  fields(s,{"id","name","player","location","tick"});text(s.at("name"));num(s.at("tick"),0,lim);
  auto c=w.data.characters.find(str(s.at("player")));auto l=w.data.locations.find(str(s.at("location")));
  if(c==w.data.characters.end()||l==w.data.locations.end()||w.data.owner_of(c->first)!=owner(id)||c->second.world!=l->second.world)throw Error("start references");
 }
}
void validate_assets(const ProfileContent& p,const Pack& pack){
 for(auto& [owner,doc]:p.life)for(auto& presentation:doc.at("presentation").as<Json::Array>()){
  auto check=[&](const Json& j){asset(j);if(!pack.contains("mods/"+owner+"/"+str(j)))throw Error("missing presentation asset");};
  for(auto k:{"portrait","background"})if(auto j=presentation.get(k))check(*j);
  if(auto j=presentation.get("ambience")){asset(*j,".wav");if(!pack.contains("mods/"+owner+"/"+str(*j)))throw Error("missing presentation audio");}
  if(auto j=presentation.get("expressions"))for(auto& [k,v]:j->as<Json::Object>())check(v);
 }
}
Dependencies profile_dependencies(const ProfileContent& p){
 Dependencies out;for(auto& [id,m]:p.manifests){auto& d=out[id];for(auto& dep:m.dependencies)d.insert(dep.id);}return out;
}
}
