#pragma once
#include "dating/script.hpp"
#include <deque>

namespace dating {
struct DialogueChoice {
 std::string id,text;
 Json requirements,actions;
 std::optional<Json> condition;
 std::optional<script::Program> program;
 std::optional<std::string> next;
 std::vector<std::pair<Json,std::optional<std::string>>> branches;
};
struct DialogueNode {std::string text;std::vector<DialogueChoice> choices;};
struct DialogueResult {std::optional<std::string> next;IntState state;};
class Dialogue {
 std::map<std::string,DialogueNode,std::less<>> nodes_;
public:
 explicit Dialogue(const Json& nodes,const std::function<bool(std::string_view)>& can_write);
 const DialogueNode& node(std::string_view id)const;
 std::vector<std::string> available(std::string_view node,const IntState&,const Tags&,const script::ScriptContext&)const;
 DialogueResult choose(std::string_view node,std::string_view choice,const IntState&,const Tags&,
                       const script::ScriptContext&,const std::function<bool(std::string_view)>& can_write,script::Fuel&)const;
};
Context condition_context(const script::ScriptContext&);

struct Activity {
 std::string id,kind;std::vector<std::string> participants;bool interruptible=true;
};
struct Event {std::string trigger;script::ScriptContext context;};
using Trace=Json::Array;
// Shared-game permission model; all enabled mod owners use the same validated gameplay API.
class RuntimeWorld {
 struct Rule;
 std::shared_ptr<const std::vector<Rule>> rules_;
 std::int64_t seed_,serial_=0;
 Trace process(std::deque<Event>);
 bool free_for(const Activity&,std::string_view except={}) const;
public:
 WorldData data;
 IntState state;
 Positions positions;
 std::map<std::string,Activity,std::less<>> active,suspended;
 RuntimeWorld(const std::map<std::string,Json::Object,std::less<>>&,std::int64_t seed=0);
 std::vector<std::string> nearby(std::string_view actor)const;
 bool busy(std::string_view actor)const;
 std::optional<std::string> location(std::string_view actor)const;
 void start(const Activity&,const std::vector<std::string>& tags={});
 void finish(std::string_view id);
 void resume(std::string_view id);
 Trace advance(std::int64_t tick,const std::set<std::string>& pinned={});
 Trace dispatch(std::string trigger,script::ScriptContext);
};
}
