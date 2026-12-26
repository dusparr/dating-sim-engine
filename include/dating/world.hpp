#pragma once
#include "dating/content.hpp"
namespace dating {
struct Location {std::string world;bool ambient;std::size_t capacity;TagQuery admission;};
struct Selector {std::optional<std::string> location;TagQuery query;};
struct Schedule {int start,end,priority;Selector selector;std::set<int> days;};
struct Character {std::string world;std::vector<Schedule> schedule;};
using Positions=std::map<std::string,std::optional<std::string>,std::less<>>;
using IntState=std::map<std::string,std::int64_t,std::less<>>;
using Context=std::map<std::string,std::string,std::less<>>;
class WorldData {
 std::set<std::string,std::less<>> mods_;
public:
 Tags tags;
 std::map<std::string,Location,std::less<>> locations;
 std::map<std::string,Character,std::less<>> characters;
 explicit WorldData(const std::map<std::string,Json::Object,std::less<>>& defs);
 std::string owner_of(std::string_view id) const;
 bool can_write_state(std::string_view id) const;
 std::vector<std::string> candidates(const std::string& character,const Selector&) const;
 Positions assignments(const Positions& previous,const std::set<std::string>& busy,std::int64_t tick,std::int64_t seed) const;
};
void validate_condition(const Json&);
bool evaluate_condition(const Json&,const Tags&,const IntState&,const Context&);
void validate_actions(const Json&,std::size_t budget=1024);
IntState run_actions(const IntState&,const Json&,const std::function<bool(std::string_view)>& can_write={},std::size_t budget=1024);
}
