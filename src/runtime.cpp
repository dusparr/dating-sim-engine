#include "dating/runtime.hpp"
#include <algorithm>

namespace dating {
namespace {
using script::Value;
const std::string& str(const Json& j){return j.as<std::string>();}
std::int64_t read_int(const IntState& s,const std::string& k){auto i=s.find(k);return i==s.end()?0:i->second;}
std::optional<std::string> dest(const Json& j){if(j.is<std::nullptr_t>())return {};require_id(str(j));return str(j);}
void text(const Json& j,std::size_t max){if(script::unicode_length(str(j))>max)throw Error("dialogue text budget");}
void writes(const Json& nodes,const std::function<bool(std::string_view)>& allow){
 for(auto& a:nodes.as<Json::Array>()){
  if(str(a.at("op"))=="if_ge"){writes(a.at("then"),allow);writes(a.at("else"),allow);}
  else if(!allow||!allow(str(a.at("key"))))throw Error("dialogue write denied");
 }
}
bool contains(const std::vector<std::string>& a,std::string_view v){return std::find(a.begin(),a.end(),v)!=a.end();}
std::optional<std::string> context_string(const script::ScriptContext& ctx,std::string_view key){
 auto i=ctx.find(key);if(i==ctx.end())return {};
 if(!i->second.is<std::string>())throw Error("event binding must be string");
 return i->second.as<std::string>();
}
void reference(std::string_view n){
 if(n.starts_with('$')){
  n.remove_prefix(1);if(n.empty()||n[0]<'a'||n[0]>'z'||n.size()>64||!std::all_of(n.begin(),n.end(),[](char c){return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_';}))throw Error("event binding");
 }else require_id(n);
}
std::optional<std::string> resolve_ref(std::string_view ref,const script::ScriptContext& c){return ref.starts_with('$')?context_string(c,ref.substr(1)):std::optional(std::string(ref));}
Json ctx_json(const script::ScriptContext& c){Json::Object o;for(auto& [k,v]:c)o.emplace(k,v.to_json());return Json(std::move(o));}
void effect(const Json& e){
 auto op=str(e.at("op"));
 if(op=="grant_tag"||op=="revoke_tag"){
  if(op=="grant_tag"){fields(e,{"op","entity","tag","duration"});auto& d=e.at("duration");if(!d.is<std::nullptr_t>())bounded_integer(d,1,525600);}
  else fields(e,{"op","entity","tag"});
  reference(str(e.at("entity")));require_tag(str(e.at("tag")));
 }else if(op=="action"){
  fields(e,{"op","actor","target","capability"});reference(str(e.at("actor")));reference(str(e.at("target")));require_id(str(e.at("capability")));
 }else if(op=="interrupt"){
  fields(e,{"op","actor","target","activity","kind","policy"});for(auto k:{"actor","target","activity"})reference(str(e.at(k)));
  require_id(str(e.at("kind")));auto policy=str(e.at("policy"));if(policy!="suspend"&&policy!="replace")throw Error("interruption policy");
 }else throw Error("world effect opcode");
}
void validate_context(const script::ScriptContext& c){
 if(c.size()>64)throw Error("event context budget");
 for(auto& [k,v]:c)if(!script::valid_name(k)||!v.scalar())throw Error("event context value");
}
}
Context condition_context(const script::ScriptContext& ctx){
 Context out;for(auto& [k,v]:ctx)if(v.is<std::string>())out.emplace(k,v.as<std::string>());return out;
}
Dialogue::Dialogue(const Json& nodes,const std::function<bool(std::string_view)>& allow){
 for(auto& n:bounded_array(nodes,256)){
  fields(n,{"id","text","choices"});auto id=str(n.at("id"));require_id(id);text(n.at("text"),4096);
  DialogueNode dn{str(n.at("text")),{}};std::set<std::string> ids;
  for(auto& c:bounded_array(n.at("choices"),16)){
   fields(c,{"id","text","requires","actions","next"},{"condition","script","branches"});
   auto cid=str(c.at("id"));require_id(cid);if(!ids.insert(cid).second)throw Error("duplicate dialogue choice");
   text(c.at("text"),512);
   DialogueChoice dc{cid,str(c.at("text")),c.at("requires"),c.at("actions"),{},{},dest(c.at("next")),{}};
   for(auto& r:bounded_array(dc.requirements,16)){fields(r,{"key","min"});require_id(str(r.at("key")));bounded_integer(r.at("min"),-1000000000,1000000000);}
   validate_actions(dc.actions);writes(dc.actions,allow);
   if(auto p=c.get("condition")){validate_condition(*p);dc.condition=*p;}
   if(auto p=c.get("script"))dc.program.emplace(str(*p));
   if(auto p=c.get("branches"))for(auto& b:bounded_array(*p,16)){fields(b,{"condition","next"});validate_condition(b.at("condition"));dc.branches.emplace_back(b.at("condition"),dest(b.at("next")));}
   dn.choices.push_back(std::move(dc));
  }
  if(!nodes_.emplace(id,std::move(dn)).second)throw Error("duplicate dialogue node");
 }
 for(auto& [id,n]:nodes_)for(auto& c:n.choices){
  if(c.next&&!nodes_.contains(*c.next))throw Error("dialogue destination");
  for(auto& [cond,next]:c.branches)if(next&&!nodes_.contains(*next))throw Error("dialogue branch destination");
 }
}
const DialogueNode& Dialogue::node(std::string_view id)const{
 auto it=nodes_.find(id);if(it==nodes_.end())throw Error("unknown dialogue node");return it->second;
}
std::vector<std::string> Dialogue::available(std::string_view id,const IntState& state,const Tags& tags,const script::ScriptContext& ctx)const{
 std::vector<std::string> out;auto cctx=condition_context(ctx);
 for(auto& c:node(id).choices){
  bool req=std::all_of(c.requirements.as<Json::Array>().begin(),c.requirements.as<Json::Array>().end(),[&](auto& r){return read_int(state,str(r.at("key")))>=bounded_integer(r.at("min"),-1000000000,1000000000);});
  if(req&&(!c.condition||evaluate_condition(*c.condition,tags,state,cctx)))out.push_back(c.id);
 }
 return out;
}
DialogueResult Dialogue::choose(std::string_view id,std::string_view choice,const IntState& state,const Tags& tags,const script::ScriptContext& ctx,const std::function<bool(std::string_view)>& allow,script::Fuel& fuel)const{
 if(!contains(available(id,state,tags,ctx),choice))throw Error("unavailable dialogue choice");
 auto& list=node(id).choices;auto& c=*std::find_if(list.begin(),list.end(),[&](auto& a){return a.id==choice;});
 writes(c.actions,allow);
 auto working=run_actions(state,c.actions,allow);
 if(c.program)working=c.program->run(working,fuel,allow,&tags,ctx);
 for(auto& [cond,next]:c.branches)if(evaluate_condition(cond,tags,working,condition_context(ctx)))return {next,std::move(working)};
 return {c.next,std::move(working)};
}
struct RuntimeWorld::Rule {
 std::string owner,id,trigger,scope;int priority;Json condition,effects;std::optional<script::Program> program;
};
RuntimeWorld::RuntimeWorld(const std::map<std::string,Json::Object,std::less<>>& defs,std::int64_t seed):seed_(seed),data(defs){
 std::vector<Rule> rules;std::set<std::string> ids;
 for(auto& [owner,def]:defs)for(auto& r:bounded_array(def.at("rules"),128)){
  fields(r,{"id","trigger","priority","scope","condition","effects"},{"script"});
  auto id=str(r.at("id")),trigger=str(r.at("trigger")),scope=str(r.at("scope"));require_id(id);require_id(trigger);
  if(data.owner_of(id)!=owner||!ids.insert(id).second||rules.size()>=256||(scope!="context"&&scope!="nearby"))throw Error("world rule identity/scope");
  validate_condition(r.at("condition"));for(auto& e:bounded_array(r.at("effects"),16))effect(e);
  Rule rule{owner,id,trigger,scope,static_cast<int>(bounded_integer(r.at("priority"),-1000,1000)),r.at("condition"),r.at("effects"),{}};
  if(auto p=r.get("script"))rule.program.emplace(str(*p));
  rules.push_back(std::move(rule));
 }
 std::sort(rules.begin(),rules.end(),[](auto& l,auto& r){return l.priority!=r.priority?l.priority>r.priority:l.id<r.id;});
 rules_=std::make_shared<const std::vector<Rule>>(std::move(rules));
}
std::optional<std::string> RuntimeWorld::location(std::string_view actor)const{auto i=positions.find(actor);return i==positions.end()?std::nullopt:i->second;}
std::vector<std::string> RuntimeWorld::nearby(std::string_view actor)const{
 std::vector<std::string> result;auto loc=location(actor);if(loc)for(auto& [id,l]:positions)if(id!=actor&&l==loc)result.push_back(id);return result;
}
bool RuntimeWorld::busy(std::string_view actor)const{
 for(auto& [id,a]:active)if(contains(a.participants,actor))return true;
 return false;
}
bool RuntimeWorld::free_for(const Activity& a,std::string_view except)const{
 for(auto& p:a.participants)for(auto& [id,b]:active)if(id!=except&&contains(b.participants,p))return false;
 return true;
}
void RuntimeWorld::start(const Activity& a,const std::vector<std::string>& tags){
 require_id(a.id);require_id(a.kind);
 if(a.id.starts_with("runtime.")||a.participants.empty()||a.participants.size()>32||active.size()+suspended.size()>=1024||active.contains(a.id)||suspended.contains(a.id)||data.tags.contains(a.id)||tags.size()>64||!free_for(a))throw Error("activity unavailable");
 std::set<std::string> participants;auto loc=location(a.participants[0]);if(!loc)throw Error("activity location");
 for(auto& p:a.participants)if(!data.characters.contains(p)||location(p)!=loc||!participants.insert(p).second)throw Error("activity participants");
 auto staging=data.tags;staging.register_entity(a.id);for(auto& t:tags)staging.grant(a.id,t,"host");
 active.emplace(a.id,a);data.tags=std::move(staging);
}
void RuntimeWorld::finish(std::string_view id){
 auto idstr=std::string(id);if(!active.contains(idstr)&&!suspended.contains(idstr))throw Error("unknown activity");
 data.tags.unregister_entity(idstr);active.erase(idstr);suspended.erase(idstr);
}
void RuntimeWorld::resume(std::string_view id){
 auto it=suspended.find(id);if(it==suspended.end()||!free_for(it->second))throw Error("cannot resume");
 auto loc=location(it->second.participants[0]);if(!loc)throw Error("resume location");
 for(auto& p:it->second.participants)if(location(p)!=loc)throw Error("resume participants");
 active.emplace(it->first,it->second);suspended.erase(it);
}
Trace RuntimeWorld::dispatch(std::string trigger,script::ScriptContext ctx){
 require_id(trigger);validate_context(ctx);auto w=*this;auto result=w.process({{std::move(trigger),std::move(ctx)}});*this=std::move(w);return result;
}
Trace RuntimeWorld::advance(std::int64_t tick,const std::set<std::string>& pinned){
 auto w=*this;auto removed=w.data.tags.advance(tick);
 std::set<std::string> busy=pinned;for(auto& p:pinned)if(!data.characters.contains(p))throw Error("unknown pinned character");
 for(auto& [id,a]:w.active)busy.insert(a.participants.begin(),a.participants.end());
 w.positions=w.data.assignments(w.positions,busy,tick,seed_);
 std::deque<Event> events;for(auto& [entity,tag]:removed)events.push_back({"tag.removed",{{"entity",Value(entity)},{"tag",Value(tag)}}});
 auto trace=w.process(std::move(events));*this=std::move(w);return trace;
}
Trace RuntimeWorld::process(std::deque<Event> queue){
 Trace trace;std::size_t work=0;script::Fuel fuel;std::set<std::tuple<std::string,std::string,std::string,std::string>> performed;
 std::vector<std::string> retired;
 auto spend=[&](std::size_t n=1){if(n>65536-work)throw Error("world work budget");work+=n;};
 auto push=[&](std::string event,script::ScriptContext c){
  if(trace.size()+queue.size()>=32)throw Error("world cascade budget");
  validate_context(c);queue.push_back({std::move(event),std::move(c)});
 };
 while(!queue.empty()){
  if(trace.size()>=32)throw Error("world cascade budget");
  auto ev=std::move(queue.front());queue.pop_front();Json::Array matched,actions,scripts;Json interrupted;
  // Match all rule/context pairs against the pre-effect state.
  struct Match {const Rule* rule;script::ScriptContext ctx;};
  std::vector<Match> matches;
  for(auto& r:*rules_)if(r.trigger==ev.trigger){
   auto match=[&](script::ScriptContext c){spend(256);if(evaluate_condition(r.condition,data.tags,state,condition_context(c)))matches.push_back({&r,std::move(c)});};
   if(r.scope=="context")match(ev.context);
   else if(auto player=context_string(ev.context,"player"))for(auto& other:nearby(*player)){auto c=ev.context;c.insert_or_assign("nearby",Value(other));match(std::move(c));}
  }
  struct Request {std::string rule,previous,actor,target,policy;Activity replacement;int priority;};
  std::vector<Request> requests;
  for(auto& m:matches){
   auto& r=*m.rule;matched.emplace_back(r.id);
   if(r.program){try{state=r.program->run(state,fuel,[&](auto k){return data.can_write_state(k);},&data.tags,m.ctx);}catch(const std::exception& e){throw Error("rule "+r.id+": "+e.what());}scripts.emplace_back(r.id);}
   for(auto& e:r.effects.as<Json::Array>()){
    spend();auto op=str(e.at("op"));auto resolve=[&](auto k){return resolve_ref(str(e.at(k)),m.ctx);};
    if(op=="grant_tag"||op=="revoke_tag"){
     auto entity=resolve("entity");if(!entity||!data.tags.contains(*entity))continue;
     auto tag=str(e.at("tag"));bool changed;
     if(op=="grant_tag"){
      auto& d=e.at("duration");auto expiry=d.is<std::nullptr_t>()?std::nullopt:std::optional(data.tags.now()+bounded_integer(d,1,525600));
      changed=data.tags.grant(*entity,tag,r.owner,expiry);
     }else changed=data.tags.revoke(*entity,tag,r.owner);
     if(changed){auto c=m.ctx;c.insert_or_assign("entity",Value(*entity));c.insert_or_assign("tag",Value(tag));push(op=="grant_tag"?"tag.added":"tag.removed",std::move(c));}
     continue;
    }
    auto actor=resolve("actor"),target=resolve("target");
    if(!actor||!target||!data.characters.contains(*actor)||!contains(nearby(*actor),*target))continue;
    if(op=="action"){
     auto cap=str(e.at("capability"));if(!performed.emplace(r.id,*actor,*target,cap).second)continue;
     actions.emplace_back(Json::Object{{"actor",Json(*actor)},{"target",Json(*target)},{"capability",Json(cap)}});
     auto c=m.ctx;c.insert_or_assign("actor",Value(*actor));c.insert_or_assign("target",Value(*target));c.insert_or_assign("capability",Value(cap));push("action.completed",std::move(c));
    }else{
     auto previous=resolve("activity");if(!previous||!active.contains(*previous))continue;
     auto& old=active.at(*previous);if(contains(old.participants,*actor)||!contains(old.participants,*target))continue;
     if(requests.size()>=128||serial_>=1000000000)throw Error("interruption request budget");
     Activity replacement{"runtime.activity."+std::to_string(++serial_),str(e.at("kind")),{*actor,*target},true};
     requests.push_back({r.id,*previous,*actor,*target,str(e.at("policy")),std::move(replacement),r.priority});
    }
   }
  }
  std::stable_sort(requests.begin(),requests.end(),[](auto& a,auto& b){return a.priority>b.priority;});
  for(auto& r:requests){
   auto it=active.find(r.previous);if(it==active.end()||!it->second.interruptible||!free_for(r.replacement,r.previous))continue;
   if(r.policy=="suspend"&&active.size()+suspended.size()>=1024)continue;
   if(active.contains(r.replacement.id)||suspended.contains(r.replacement.id)||data.tags.contains(r.replacement.id))continue;
   if(r.policy=="suspend")suspended.emplace(it->first,it->second);else retired.push_back(it->first);
   active.erase(it);active.emplace(r.replacement.id,r.replacement);data.tags.register_entity(r.replacement.id);
   interrupted=Json(r.rule);auto c=ev.context;c.insert_or_assign("actor",Value(r.actor));c.insert_or_assign("target",Value(r.target));
   c.insert_or_assign("previous_activity",Value(r.previous));c.insert_or_assign("activity",Value(r.replacement.id));push("activity.interrupted",std::move(c));break;
  }
  Json::Object record{{"event",Json(ev.trigger)},{"context",ctx_json(ev.context)},{"rules",Json(std::move(matched))},{"actions",Json(std::move(actions))},{"interruption",std::move(interrupted)}};
  if(!scripts.empty())record.emplace("scripts",Json(std::move(scripts)));
  trace.emplace_back(std::move(record));
  if(trace.size()+queue.size()>32)throw Error("world cascade budget");
 }
 for(auto& id:retired)data.tags.unregister_entity(id);
 return trace;
}
}
