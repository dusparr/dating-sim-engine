#include "dating/world.hpp"
#include <algorithm>
#include <numeric>
namespace dating {
namespace {
const std::string& str(const Json& j){return j.as<std::string>();}
std::vector<std::string> opt_tags(const Json& j,std::string_view k){auto p=j.get(k);return p?tag_list(*p):std::vector<std::string>{};}
TagQuery tag_query(const Json& j){return {opt_tags(j,"all_tags"),opt_tags(j,"any_tags"),opt_tags(j,"exclude_tags"),false};}
Selector selector(const Json& j){
 fields(j,{},{"location","all_tags","any_tags","exclude_tags","allow_all"});
 Selector s{{},tag_query(j)};
 if(auto p=j.get("location")){require_id(str(*p));s.location=str(*p);}
 if(auto p=j.get("allow_all"))s.query.allow_all=p->as<bool>();
 if(!s.location&&s.query.all.empty()&&s.query.any.empty()&&!s.query.allow_all)throw Error("empty selector");
 return s;
}
std::vector<Schedule> schedules(const Json& j){
 std::vector<Schedule> out;
 for(auto& r:bounded_array(j,32)){
  fields(r,{"start","end","priority","selector"},{"days"});
  auto start=bounded_integer(r.at("start"),0,1439),end=bounded_integer(r.at("end"),start+1,1440);
  Schedule s{static_cast<int>(start),static_cast<int>(end),static_cast<int>(bounded_integer(r.at("priority"),-1000,1000)),selector(r.at("selector")),{0,1,2,3,4,5,6}};
  if(auto d=r.get("days")){s.days.clear();for(auto& day:bounded_array(*d,7))if(!s.days.insert(static_cast<int>(bounded_integer(day,0,6))).second)throw Error("schedule day duplicate");if(s.days.empty())throw Error("schedule days");}
  out.push_back(std::move(s));
 }
 return out;
}
std::int64_t get_state(const IntState& state,const std::string& key){
 auto it=state.find(key);return it==state.end()?0:it->second;
}
std::int64_t state_integer(const Json& j){return bounded_integer(j,-1000000000,1000000000);}
bool binding(std::string_view id){
 if(!id.starts_with('$')||id.size()<2||id.size()>65||id[1]<'a'||id[1]>'z')return false;
 return std::all_of(id.begin()+2,id.end(),[](char c){return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_';});
}
void cond(const Json& j,int depth,std::size_t& count){
 if(depth>12||++count>256)throw Error("condition budget");
 auto& op=str(j.at("op"));
 if(op=="all"||op=="any"){
  fields(j,{"op","conditions"});auto& a=bounded_array(j.at("conditions"),32);if(a.empty())throw Error("condition group");
  for(auto& c:a)cond(c,depth+1,count);
 }else if(op=="state_ge"){
  fields(j,{"op","key","value"});require_id(str(j.at("key")));state_integer(j.at("value"));
 }else if(op=="tags"){
  fields(j,{"op","entity"},{"all_tags","any_tags","exclude_tags"});auto& id=str(j.at("entity"));if(!binding(id))require_id(id);
  auto q=tag_query(j);if(q.all.empty()&&q.any.empty()&&q.exclude.empty())throw Error("empty predicate");
 }else throw Error("condition opcode");
}
bool evaluate(const Json& j,const Tags& tags,const IntState& state,const Context& ctx){
 auto& op=str(j.at("op"));
 if(op=="all"||op=="any"){
  auto& a=j.at("conditions").as<Json::Array>();auto test=[&](const Json& c){return evaluate(c,tags,state,ctx);};
  return op=="all"?std::all_of(a.begin(),a.end(),test):std::any_of(a.begin(),a.end(),test);
 }
 if(op=="state_ge")return get_state(state,str(j.at("key")))>=state_integer(j.at("value"));
 auto id=str(j.at("entity"));if(id.starts_with('$')){
  auto p=ctx.find(id.substr(1));if(p==ctx.end())return false;id=p->second;
 }
 require_id(id);return tags.matches(id,tag_query(j));
}
void actions(const Json& j,std::size_t budget,int depth,std::size_t& count){
 if(depth>16)throw Error("action nesting");
 for(auto& n:bounded_array(j,budget)){
  if(++count>budget)throw Error("static instruction budget");
  auto& op=str(n.at("op"));require_id(str(n.at("key")));state_integer(n.at("value"));
  if(op=="set"||op=="add")fields(n,{"op","key","value"});
  else if(op=="if_ge"){fields(n,{"op","key","value","then","else"});actions(n.at("then"),budget,depth+1,count);actions(n.at("else"),budget,depth+1,count);}
  else throw Error("unsupported instruction");
 }
}
}
WorldData::WorldData(const std::map<std::string,Json::Object,std::less<>>& defs){
 if(defs.size()>128)throw Error("world mod budget");
 for(auto& [mod,d]:defs){
  require_id(mod);auto first=mod.substr(0,mod.find('.'));if(mod.size()>100||first=="runtime"||first=="static"||first=="host")throw Error("reserved owner namespace");
  mods_.insert(mod);
 }
 for(auto& [mod,d]:defs){
  Json j(d);fields(j,{"locations","characters","rules"});
  // The rule records are loaded and retained by ProfileContent; this slice does not execute them.
  bounded_array(j.at("rules"),128);
  for(auto& l:bounded_array(j.at("locations"),256)){
   fields(l,{"id","world","tags","allow_ambient","capacity","required_character_tags","excluded_character_tags"});
   auto id=str(l.at("id")),world=str(l.at("world"));require_id(id);require_id(world);
   if(owner_of(id)!=mod||locations.size()>=512)throw Error("location ownership or budget");
   tags.register_entity(id);
   for(auto& t:tag_list(l.at("tags")))tags.grant(id,t,"static."+mod);
   locations.emplace(id,Location{world,l.at("allow_ambient").as<bool>(),static_cast<std::size_t>(bounded_integer(l.at("capacity"),1,512)),{tag_list(l.at("required_character_tags")),{},tag_list(l.at("excluded_character_tags")),false}});
  }
  for(auto& c:bounded_array(j.at("characters"),256)){
   fields(c,{"id","world","tags","schedule"});
   auto id=str(c.at("id")),world=str(c.at("world"));require_id(id);require_id(world);
   if(owner_of(id)!=mod||characters.size()>=512)throw Error("character ownership or budget");
   tags.register_entity(id);for(auto& t:tag_list(c.at("tags")))tags.grant(id,t,"static."+mod);
   characters.emplace(id,Character{world,schedules(c.at("schedule"))});
  }
 }
}
std::string WorldData::owner_of(std::string_view id) const{
 std::string owner;
 for(auto& mod:mods_)if(mod.size()>owner.size()&&id.size()>mod.size()&&id.starts_with(mod)&&id[mod.size()]=='.')owner=mod;
 return owner;
}
bool WorldData::can_write_state(std::string_view id) const{return valid_id(id)&&!owner_of(id).empty();}
std::vector<std::string> WorldData::candidates(const std::string& c,const Selector& s) const{
 std::vector<std::string> ids,out;
 if(s.location){if(tags.matches(*s.location,s.query))ids.push_back(*s.location);}else ids=tags.find(s.query);
 for(auto& id:ids){auto it=locations.find(id);if(it!=locations.end()&&it->second.ambient&&tags.matches(c,it->second.admission))out.push_back(id);}
 return out;
}
Positions WorldData::assignments(const Positions& prev,const std::set<std::string>& busy,std::int64_t tick,std::int64_t seed) const{
 if(tick<0||tick>1000000000000LL)throw Error("clock");
 Positions result;std::map<std::string,std::size_t> occupancy;
 for(auto& [l,d]:locations)occupancy[l]=0;
 for(auto& [id,c]:characters)if(busy.contains(id)){
  auto p=prev.find(id);auto &v=result[id];if(p!=prev.end())v=p->second;if(v&&occupancy.contains(*v))++occupancy[*v];
 }
 for(auto& [id,c]:characters){
  if(busy.contains(id))continue;
  std::vector<std::size_t> order(c.schedule.size());std::iota(order.begin(),order.end(),0);
  std::stable_sort(order.begin(),order.end(),[&](auto a,auto b){return c.schedule[a].priority>c.schedule[b].priority;});
  std::optional<std::string> chosen;
  for(auto i:order){
   auto& s=c.schedule[i];auto minute=tick%1440;if(!s.days.contains(static_cast<int>(tick/1440%7))||minute<s.start||minute>=s.end)continue;
   auto eligible=candidates(id,s.selector);
   std::erase_if(eligible,[&](auto& l){auto& d=locations.at(l);return d.world!=c.world||occupancy.at(l)>=d.capacity;});
   if(eligible.empty())continue;
   auto p=prev.find(id);
   if(p!=prev.end()&&p->second&&std::find(eligible.begin(),eligible.end(),*p->second)!=eligible.end())chosen=p->second;
   else {
    auto prefix=std::to_string(seed)+"|"+std::to_string(tick/1440)+"|"+id+"|"+std::to_string(i)+"|";
    std::optional<std::pair<std::string,std::string>> best;
    for(auto& l:eligible){auto rank=std::pair{sha256(prefix+l),l};if(!best||rank<*best)best=std::move(rank);}
    chosen=best->second;
   }
   break;
  }
  result[id]=chosen;if(chosen)++occupancy[*chosen];
 }
 return result;
}
void validate_condition(const Json& j){std::size_t n=0;cond(j,0,n);}
bool evaluate_condition(const Json& j,const Tags& tags,const IntState& state,const Context& ctx){validate_condition(j);return evaluate(j,tags,state,ctx);}
void validate_actions(const Json& j,std::size_t budget){if(!budget||budget>1024)throw Error("instruction budget");std::size_t n=0;actions(j,budget,0,n);}
IntState run_actions(const IntState& state,const Json& script,const std::function<bool(std::string_view)>& can_write,std::size_t budget){
 validate_actions(script,budget);
 if(state.size()>4096)throw Error("state budget");
 for(auto& [k,v]:state){require_id(k);if(v<-1000000000||v>1000000000)throw Error("state integer");}
 auto working=state;auto remaining=budget;
 std::function<void(const Json&)> exec=[&](const Json& nodes){
  for(auto& n:nodes.as<Json::Array>()){
   if(!remaining)throw Error("instruction budget");
   --remaining;auto& op=str(n.at("op"));auto& key=str(n.at("key"));auto v=state_integer(n.at("value"));
   if(op=="if_ge")exec(n.at(get_state(working,key)>=v?"then":"else"));
   else {
    if(can_write&&!can_write(key))throw Error("state write denied");
    auto next=op=="set"?v:get_state(working,key)+v;
    if(next<-1000000000||next>1000000000)throw Error("state integer");
    if(!working.contains(key)&&working.size()>=4096)throw Error("state budget");
    working[key]=next;
   }
  }
 };
 exec(script);return working;
}
}
