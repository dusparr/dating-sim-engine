#include "dating/tags.hpp"
#include <algorithm>
namespace dating {
namespace {
bool lower(char c){return c>='a'&&c<='z';} bool upper(char c){return c>='A'&&c<='Z';}
bool digit(char c){return c>='0'&&c<='9';}
bool upper_tag(std::string_view s){return !s.empty()&&s.size()<=64&&upper(s[0])&&std::all_of(s.begin(),s.end(),[](char c){return upper(c)||digit(c)||c=='_';});}
void validate(const TagQuery& q){for(auto group:{&q.all,&q.any,&q.exclude}){if(group->size()>64)throw Error("tag selector budget");for(auto& t:*group)require_tag(t);}}
}
bool valid_id(std::string_view s){return !s.empty()&&s.size()<=128&&lower(s[0])&&std::all_of(s.begin(),s.end(),[](char c){return lower(c)||digit(c)||c=='_'||c=='.';});}
bool valid_tag(std::string_view s){auto p=s.find(':');return p==std::string_view::npos?upper_tag(s):valid_id(s.substr(0,p))&&upper_tag(s.substr(p+1));}
void require_id(std::string_view s){if(!valid_id(s))throw Error("identifier");}
void require_tag(std::string_view s){if(!valid_tag(s))throw Error("tag");}
std::vector<std::string> tag_list(const Json& j){std::vector<std::string> out;for(auto& v:bounded_array(j,64)){auto s=v.as<std::string>();require_tag(s);out.push_back(std::move(s));}return out;}
void Tags::register_entity(const std::string& e){require_id(e);if(entities_.size()>=20000||!entities_.emplace(e,Grants{}).second)throw Error("entity limit or duplicate");}
void Tags::unregister_entity(const std::string& e){
 auto i=entities_.find(e);if(i==entities_.end())throw Error("unknown entity");
 for(auto& [tag,sources]:i->second){count_-=sources.size();auto t=index_.find(tag);t->second.erase(e);if(t->second.empty())index_.erase(t);}
 entities_.erase(i);
}
bool Tags::grant(const std::string& e,const std::string& t,const std::string& owner,std::optional<std::int64_t> expiry){
 require_id(owner);require_tag(t);if(expiry&&(*expiry<=now_||*expiry>1000000000000LL))throw Error("expiry");
 auto i=entities_.find(e);if(i==entities_.end())throw Error("unknown entity");
 auto& g=i->second;auto it=g.find(t);bool added=it==g.end();
 if(added||!it->second.contains(owner)){
  if(count_>=200000||(added&&g.size()>=256)||(!added&&it->second.size()>=64))throw Error("grant budget");
  ++count_;
 }
 g[t][owner]=expiry;index_[t].insert(e);return added;
}
bool Tags::revoke(const std::string& e,const std::string& t,const std::string& owner){
 auto i=entities_.find(e);if(i==entities_.end())throw Error("unknown entity");
 auto a=i->second.find(t);if(a==i->second.end()||!a->second.erase(owner))return false;
 --count_;if(!a->second.empty())return false;
 i->second.erase(a);auto p=index_.find(t);p->second.erase(e);if(p->second.empty())index_.erase(p);return true;
}
std::vector<std::pair<std::string,std::string>> Tags::advance(std::int64_t tick){
 if(tick<now_||tick>1000000000000LL)throw Error("clock");
 std::vector<std::tuple<std::string,std::string,std::string>> expired;
 for(auto& [e,g]:entities_)for(auto& [t,src]:g)for(auto& [o,expiry]:src)if(expiry&&*expiry<=tick)expired.emplace_back(e,t,o);
 now_=tick;std::vector<std::pair<std::string,std::string>> out;
 for(auto& [e,t,o]:expired){if(revoke(e,t,o))out.emplace_back(e,t);}
 return out;
}
bool Tags::matches(std::string_view e,const TagQuery& q) const{
 validate(q);auto i=entities_.find(e);if(i==entities_.end())return false;
 auto has=[&](const std::string& s){return i->second.contains(s);};
 return std::all_of(q.all.begin(),q.all.end(),has)&&(q.any.empty()||std::any_of(q.any.begin(),q.any.end(),has))&&std::none_of(q.exclude.begin(),q.exclude.end(),has);
}
std::vector<std::string> Tags::find(const TagQuery& q) const{
 validate(q);if(q.all.empty()&&q.any.empty()&&!q.allow_all)throw Error("unbounded selector requires opt-in");
 std::set<std::string> candidates;
 if(!q.all.empty()){
  const std::set<std::string>* smallest=nullptr;
  for(auto& t:q.all){auto it=index_.find(t);if(it==index_.end())return {};if(!smallest||it->second.size()<smallest->size())smallest=&it->second;}
  candidates=*smallest;
 }else if(!q.any.empty()){for(auto& t:q.any){auto it=index_.find(t);if(it!=index_.end())candidates.insert(it->second.begin(),it->second.end());}}
 else for(auto& [e,g]:entities_)candidates.insert(e);
 std::vector<std::string> out;for(auto& e:candidates)if(matches(e,q))out.push_back(e);return out;
}
Json Tags::describe(std::string_view entity)const{
 auto found=entities_.find(entity);if(found==entities_.end())throw Error("unknown diagnostic entity");
 Json::Array out;
 for(auto& [tag,sources]:found->second){
  if(out.size()>=128)break;
  Json::Array grants;
  for(auto& [source,expires]:sources){
   if(grants.size()>=16)break;
   Json::Object grant;
   grant.emplace("source",Json(source));
   if(expires)grant.emplace("expires",Json(*expires));
   else grant.emplace("expires",Json());
   grants.emplace_back(std::move(grant));
  }
  out.emplace_back(Json::Object{{"tag",Json(tag)},{"grants",Json(std::move(grants))},{"source_count",Json(static_cast<std::int64_t>(sources.size()))}});
 }
 return Json(Json::Object{{"tags",Json(std::move(out))},{"tag_count",Json(static_cast<std::int64_t>(found->second.size()))}});
}

}
