#pragma once
#include <tuple>
#include "dating/json.hpp"
#include <optional>
#include <set>

namespace dating {
bool valid_id(std::string_view id);
bool valid_tag(std::string_view tag);
void require_id(std::string_view id);
void require_tag(std::string_view tag);
struct TagQuery {std::vector<std::string> all,any,exclude;bool allow_all=false;};
class Tags {
 using Sources=std::map<std::string,std::optional<std::int64_t>,std::less<>>;
 using Grants=std::map<std::string,Sources,std::less<>>;
 std::map<std::string,Grants,std::less<>> entities_;
 std::map<std::string,std::set<std::string>,std::less<>> index_;
 std::size_t count_=0;std::int64_t now_=0;
public:
 void register_entity(const std::string&);
 void unregister_entity(const std::string&);
 bool contains(std::string_view e) const{return entities_.contains(e);}
 bool grant(const std::string&,const std::string&,const std::string&,std::optional<std::int64_t> expires={});
 bool revoke(const std::string&,const std::string&,const std::string&);
 std::vector<std::pair<std::string,std::string>> advance(std::int64_t tick);
 bool matches(std::string_view entity,const TagQuery& q={}) const;
 std::vector<std::string> find(const TagQuery&) const;
 Json describe(std::string_view entity)const;
 std::int64_t now() const{return now_;}
 std::size_t grants() const{return count_;}
};
std::vector<std::string> tag_list(const Json& j);
}
