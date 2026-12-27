#pragma once
#include "dating/runtime.hpp"
#include "dating/vault.hpp"

namespace dating {
using RecordMap=std::map<std::string,Json,std::less<>>;
using LifeDocuments=std::map<std::string,Json::Object,std::less<>>;
using StatePair=std::pair<std::string,std::string>;
using StateTriple=std::tuple<std::string,std::string,std::string>;
using Dependencies=std::map<std::string,std::set<std::string>,std::less<>>;

class LifeContent {
 std::map<std::string,RecordMap,std::less<>> records_;
 std::map<std::string,std::string,std::less<>> owners_;
 std::map<std::string,Dialogue,std::less<>> dialogues_;
 std::map<std::string,script::Program,std::less<>> programs_;
public:
 explicit LifeContent(const RuntimeWorld&,const LifeDocuments&);
 const RecordMap& records(std::string_view group) const;
 const Json& record(std::string_view group,std::string_view id) const;
 const std::string& owner(std::string_view id) const;
 const Dialogue& dialogue(std::string_view id)const;
 const script::Program& program(std::string_view key)const;
 static std::string program_key(std::string_view id,std::string_view hook);
};
Json stat_value(const Json& spec,const Json& value);
Selector read_selector(const Json&);
void validate_assets(const ProfileContent&,const Pack&);
Dependencies profile_dependencies(const ProfileContent&);

struct MiniSession {std::int64_t round=0;Json::Object vars;std::optional<std::string> result;};
struct LifeSession {
 std::string id,activity,partner;std::optional<std::string> booking,node;
 std::optional<MiniSession> mini;std::size_t draws=0;
};
struct Appointment {std::string activity,partner,location;std::int64_t tick;bool used=false;};

// Local native gameplay candidate. UI, save-profile authentication, vault filesystem
// permissions and remote installation remain trusted-host work.
class LifeGame {
 std::shared_ptr<const LifeContent> content_;
 Dependencies deps_;
 std::int64_t seed_,serial_=0;
 std::string start_id_,fingerprint_;
 std::map<StatePair,Json> values_;
 std::map<StateTriple,std::int64_t> relations_;
 std::map<StatePair,std::int64_t> items_;
 std::map<std::string,Appointment,std::less<>> appointments_;
 std::optional<LifeSession> session_;
 Json last_minigame_;
 std::optional<Json::Object> vault_data_,vault_initial_;
 Json::Array journal_,history_,encounter_log_;
 std::map<std::string,std::int64_t,std::less<>> encounter_due_;
 void panel_action(const Json&,script::Fuel&);
 void encounters(std::string_view,std::int64_t,script::Fuel&);
 std::set<StatePair> quest_progress_;
 std::set<std::string> quest_visible_;
 void update_quests();
 bool condition(const Json&)const;
 void history_line(std::string,std::string,std::string);
 Trace trace_;
 void append_trace(Trace);
 void require_character(std::string_view)const;
 Json set_stat(const std::string&,const std::string&,const Json&);
 std::int64_t set_relation(const std::string&,const std::string&,const std::string&,std::int64_t);
 std::int64_t set_item(const std::string&,const std::string&,std::int64_t);
 std::string relation_tags(const std::string&,const std::string&,const std::string&);
 script::ScriptContext bindings(std::string_view partner)const;
 std::pair<std::string,std::string> roles(const Json&,std::string_view partner)const;
 Json measure(const Json&,std::string_view partner)const;
 bool requirements(const Json&,std::string_view partner)const;
 void effects(const Json&,std::string_view partner);
 bool can_enter(std::string_view loc)const;
 bool busy()const;
 void advance(std::int64_t minutes);
 std::optional<std::string> due(std::string_view activity,std::string_view partner)const;
 void hook(std::string_view key,script::Fuel&,script::ScriptContext extra={});
 void execute(const Json&,script::Fuel&);
 void travel(std::string_view);
 void book(const Json&);
 void start(std::string_view,std::string_view,script::Fuel&);
 void choose(std::string_view,script::Fuel&);
 void complete(script::Fuel&);
 void resolve();
public:
 RuntimeWorld world;
 std::string player;
 LifeGame(const ProfileContent&,std::string_view start,std::int64_t seed=0,std::string_view profile_identity={});
 static LifeGame from_pack(Pack&,std::string_view start,std::int64_t seed=0);
 static LifeGame restore(Pack&,std::string_view save,bool allow_vault=false);
 std::string save()const;
 const std::string& fingerprint()const{return fingerprint_;}
 std::int64_t tick()const{return world.data.tags.now();}
 std::optional<std::string> location()const{return world.location(player);}
 Json stat(const std::string&,const std::string&)const;
 std::int64_t relation(const std::string&,const std::string&,const std::string&)const;
 std::int64_t item_count(const std::string&,const std::string&)const;
 static std::string relation_entity(std::string_view,std::string_view);
 std::vector<std::string> available(std::string_view partner,std::optional<std::string> loc={},bool booking=false)const;
 std::vector<std::string> choices()const;
 std::string dialogue_text()const;
 Json calendar()const;
 Json snapshot()const;
 Json player_view()const;
 Json diagnostics(std::string_view entity)const;
 const Trace& command(const Json& command);
 const Json::Array& journal()const{return journal_;}
 // Trusted host authorization only, before the first command. No script sees a path.
 void enable_vault(const Json::Object& approved_snapshot);
 const std::optional<Json::Object>& vault_snapshot()const{return vault_data_;}
};
}
