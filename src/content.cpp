#include "dating/content.hpp"
#include <algorithm>
#include <sstream>
#include <array>
#include <set>

namespace dating {
const std::vector<std::string> world_groups={"locations","characters","rules"};
const std::vector<std::string> life_groups={"stats","relationships","routes","activities","presentation","starts","dialogues","items","exports","minigames","quests","panels","relationship_seeds","encounters"};
namespace {
bool digit(char c){return c>='0'&&c<='9';}bool lower(char c){return c>='a'&&c<='z';}
bool alnum(char c){return digit(c)||lower(c);}
std::string str(const Json& j){return j.as<std::string>();}
void check_constraint(std::string_view c){(void)version_matches(Version("0.0.0"),c);}
std::vector<std::string> ids(const Json& j){std::vector<std::string> result;for(auto& v:bounded_array(j,128)){auto s=str(v);if(!valid_mod_id(s))throw Error("manifest ID");result.push_back(std::move(s));}return result;}
}
bool valid_doc_name(std::string_view s){
 if(s.size()>240||!s.ends_with(".json"))return false;
 s.remove_suffix(5);if(s.empty())return false;
 while(true){auto p=s.find('/');auto part=s.substr(0,p);
  if(part.empty()||!std::all_of(part.begin(),part.end(),[](char c){return alnum(c)||(c>='A'&&c<='Z')||c=='_'||c=='-';}))return false;
  if(p==std::string_view::npos)return true;
  s.remove_prefix(p+1);
 }
}
Json::Object load_documents(const ReadDocument& read,const std::string& entry,const std::vector<std::string>& groups){
 Json::Object result;for(auto& k:groups)result.emplace(k,Json(Json::Array{}));
 std::set<std::string> seen,active;std::size_t total=0;
 std::function<void(const std::string&,std::size_t)> visit;
 visit=[&](const std::string& path,std::size_t depth){
  if(!valid_doc_name(path))throw Error("document path");
  if(active.contains(path))throw Error("cyclic document includes");
  if(seen.contains(path))return;
  if(depth>12||seen.size()+active.size()>=64)throw Error("include budget");
  auto raw=read(path);if(raw.size()>2u*1024u*1024u||raw.size()>8u*1024u*1024u-total)throw Error("document budget");
  total+=raw.size();auto d=parse_json(raw);
  for(auto& [k,v]:d.as<Json::Object>())if(k!="includes"&&!result.contains(k))throw Error("document fields");
  active.insert(path);
  if(auto in=d.get("includes"))for(auto& child:bounded_array(*in,32))visit(str(child),depth+1);
  for(auto& [key,records]:result)if(auto p=d.get(key)){
   auto& dest=std::get<Json::Array>(records.value);auto& src=bounded_array(*p,256);
   if(src.size()>256-dest.size())throw Error("record budget");
   dest.insert(dest.end(),src.begin(),src.end());
  }
  active.erase(path);seen.insert(path);
 };
 visit(entry,0);return result;
}
Json::Object load_package_documents(Pack& pack,const std::string& entry,const std::string& prefix,const std::vector<std::string>& groups){
 if(prefix.empty()){if(pack.kind()!="mod")throw Error("pack kind");}
 else{
  if(pack.kind()!="profile"||!prefix.starts_with("mods/")||!prefix.ends_with('/')||!valid_mod_id(std::string_view(prefix).substr(5,prefix.size()-6)))throw Error("profile prefix");
 }
 return load_documents([&](const std::string& name){return pack.read(prefix+name);},entry,groups);
}
Version::Version(std::string_view s){
 if(s.empty()||s.size()>64)throw Error("version");
 for(std::size_t i=0;i<3;++i){
  auto p=s.find('.');if((i<2)==(p==std::string_view::npos))throw Error("version");
  auto part=s.substr(0,p);if(part.empty()||(part.size()>1&&part[0]=='0')||!std::all_of(part.begin(),part.end(),digit))throw Error("version");
  parts[i]=std::string(part);if(p!=std::string_view::npos)s.remove_prefix(p+1);
 }
}
std::strong_ordering Version::operator<=>(const Version& o) const{
 for(std::size_t i=0;i<3;++i){if(auto n=parts[i].size()<=>o.parts[i].size();n!=0)return n;if(auto n=parts[i]<=>o.parts[i];n!=0)return n;}
 return std::strong_ordering::equal;
}
bool version_matches(const Version& v,std::string_view c){
 if(c=="*")return true;
 if(c.empty()||c.size()>128)throw Error("constraint");
 std::istringstream input{std::string(c)};std::string w;bool ok=true,any=false;
 while(input>>w){any=true;std::string op="=";std::string_view rhs=w;
  if(rhs.starts_with(">=")||rhs.starts_with("<=")){op=rhs.substr(0,2);rhs.remove_prefix(2);}
  else if(rhs.starts_with('>')||rhs.starts_with('<')||rhs.starts_with('=')){op=rhs.substr(0,1);rhs.remove_prefix(1);}
  auto cmp=v<=>Version(rhs);bool pass=op=="="?cmp==0:op==">="?cmp>=0:op=="<="?cmp<=0:op==">"?cmp>0:cmp<0;
  ok=ok&&pass;
 }
 if(!any)throw Error("constraint");
 return ok;
}
bool valid_mod_id(std::string_view s){
 if(s.empty()||s.size()>128||!alnum(s.front())||!alnum(s.back()))return false;
 bool seen=false,prev=false;
 for(char c:s){if(c=='.'||c=='-'){if(prev)return false;prev=true;seen=true;}else if(alnum(c))prev=false;else return false;}return seen;
}
Manifest parse_manifest(const Json& j){
 fields(j,{"id","version","engine","dependencies","conflicts","provides"});
 Manifest m{str(j.at("id")),str(j.at("version")),str(j.at("engine")),{},ids(j.at("conflicts")),ids(j.at("provides")),j};
 if(!valid_mod_id(m.id))throw Error("manifest id");
 (void)Version(m.version);check_constraint(m.engine);
 for(auto& d:bounded_array(j.at("dependencies"),128)){
  fields(d,{"id","constraint"});Dependency dep{str(d.at("id")),str(d.at("constraint"))};
  if(!valid_mod_id(dep.id))throw Error("dependency id");
  check_constraint(dep.constraint);m.dependencies.push_back(std::move(dep));
 }
 return m;
}
Selection resolve_dependencies(const std::vector<Manifest>& manifests,const Roots& roots,const std::string& engine,std::size_t budget){
 if(manifests.size()>4096||roots.size()>128||!budget||budget>10000)throw Error("resolution input budget");
 std::map<std::string,std::map<Version,const Manifest*>,std::less<>> index;
 for(auto& m:manifests){
  auto& by=index[m.id];auto [i,inserted]=by.emplace(Version(m.version),&m);
  if(!inserted&&i->second->source!=m.source)throw Error("ambiguous version");
 }
 using Require=std::map<std::string,std::vector<std::string>,std::less<>>;
 Require required;for(auto& [k,c]:roots){if(!valid_mod_id(k))throw Error("root id");check_constraint(c);required[k].push_back(c);}
 std::map<std::string,const Manifest*,std::less<>> chosen;
 std::size_t attempts=0;
 auto has=[](const std::vector<std::string>& v,const std::string& id){return std::find(v.begin(),v.end(),id)!=v.end();};
 auto meets=[](const Version& v,const std::vector<std::string>& cs){return std::all_of(cs.begin(),cs.end(),[&](auto& c){return version_matches(v,c);});};
 auto ev=Version(engine);
 std::function<bool(Require&)> search=[&](Require& req){
  if(++attempts>budget||chosen.size()>128||req.size()>128)throw Error("resolution budget");
  for(auto& [id,m]:chosen)if(!meets(Version(m->version),req.at(id)))return false;
  auto missing=std::find_if(req.begin(),req.end(),[&](auto& kv){return !chosen.contains(kv.first);});
  if(missing==req.end())return true;
  auto found=index.find(missing->first);if(found==index.end())return false;
  for(auto it=found->second.rbegin();it!=found->second.rend();++it){
   auto* m=it->second;
   if(!version_matches(ev,m->engine)||!meets(it->first,missing->second)||has(m->conflicts,m->id))continue;
   if(std::any_of(chosen.begin(),chosen.end(),[&](auto& v){return has(m->conflicts,v.first)||has(v.second->conflicts,m->id);}))continue;
   auto next=req;for(auto& dep:m->dependencies)next[dep.id].push_back(dep.constraint);
   chosen[m->id]=m;if(search(next))return true;chosen.erase(m->id);
  }return false;
 };
 if(!search(required))throw Error("no compatible configuration");
 Selection out;for(auto& [id,m]:chosen)out.emplace(id,*m);return out;
}
ProfileContent load_profile(Pack& p,const std::string& engine){
 if(p.kind()!="profile")throw Error("not a profile");
 p.verify();
 auto d=parse_json(p.read("profile.json",1024*1024));fields(d,{"compiler","lock"});
 if(str(d.at("compiler"))!="container-v1")throw Error("profile compiler");
 auto& lock=d.at("lock");fields(lock,{"schema_version","packages"});bounded_integer(lock.at("schema_version"),1,1);
 Roots roots;std::vector<Manifest> manifests;ProfileContent out;
 std::uint64_t document_bytes=0;std::map<std::string,std::size_t> world_counts,life_counts;
 for(auto& item:bounded_array(lock.at("packages"),128)){
  fields(item,{"id","version","sha256"});auto mod=str(item.at("id")),ver=str(item.at("version"));
  if(!valid_mod_id(mod)||!valid_digest(str(item.at("sha256")))||!roots.emplace(mod,ver).second)throw Error("profile identity");
  auto prefix="mods/"+mod+"/";auto m=parse_manifest(parse_json(p.read(prefix+"manifest.json",1024*1024)));
  if(m.id!=mod||m.version!=ver)throw Error("profile manifest mismatch");
  manifests.push_back(std::move(m));
  auto groups=[&](const std::string& entry,const std::vector<std::string>& keys){
   if(p.contains(prefix+entry))return load_documents([&](const std::string& name){
    auto it=p.entries().find(prefix+name);if(it==p.entries().end())throw Error("missing document");
    if(it->second.length>64u*1024u*1024u-document_bytes)throw Error("profile document byte budget");
    document_bytes+=it->second.length;return p.read(prefix+name);
   },entry,keys);
   Json::Object empty;for(auto& k:keys)empty.emplace(k,Json(Json::Array{}));return empty;
  };
  auto w=groups("world.json",world_groups),l=groups("life.json",life_groups);
  for(auto& [k,v]:w){world_counts[k]+=v.as<Json::Array>().size();if(world_counts[k]>(k=="rules"?256u:512u))throw Error("profile world record budget");}
  for(auto& [k,v]:l){life_counts[k]+=v.as<Json::Array>().size();if(life_counts[k]>512)throw Error("profile life record budget");}
  out.world.emplace(mod,std::move(w));out.life.emplace(mod,std::move(l));
 }
 out.manifests=resolve_dependencies(manifests,roots,engine);
 if(out.manifests.size()!=roots.size())throw Error("profile dependencies");
 return out;
}
}
