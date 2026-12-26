#include "dating/world.hpp"
#include "dating/detail/windows_vault_path.hpp"
#include <iostream>
#include <limits>
using namespace dating;
namespace {
int checks=0;
void check(bool v){++checks;if(!v)throw Error("native check failed #"+std::to_string(checks));}
template<class F> void rejects(F f){++checks;try{f();}catch(const std::exception&){return;}throw Error("expected rejection #"+std::to_string(checks));}
Json j(std::string_view s){return parse_json(s);}
Manifest manifest(const std::string& id,const std::string& version,const std::string& deps="[]",const std::string& conflicts="[]"){
 return parse_manifest(j("{\"id\":\""+id+"\",\"version\":\""+version+"\",\"engine\":\"*\",\"dependencies\":"+deps+",\"conflicts\":"+conflicts+",\"provides\":[]}"));
}
void json_tests(){
 auto a=j(R"({"a":[true,null,-9223372036854775808,"\ud83d\ude00"],"z":"é"})");
 check(a.at("a").as<Json::Array>()[2].as<std::int64_t>()==std::numeric_limits<std::int64_t>::min());
 check(a.at("a").as<Json::Array>()[3].as<std::string>()=="😀");check(j(dump_json(a))==a);
 check(dump_json_ascii(j(R"JSON({"a":"\u0000\b\f\n\r\t\u007f😀é/\\"})JSON"))==R"JSON({"a":"\u0000\b\f\n\r\t\u007f\ud83d\ude00\u00e9/\\"})JSON");
 for(auto bad:{"{\"x\":1,\"x\":2}","[1,]","01","1.5","NaN","9223372036854775808","false x","\"\\ud800\"","\"\\udc00\"","{\"x\":1,}","[\"\xc0\xaf\"]","[\"\xed\xa0\x80\"]"})rejects([&]{j(bad);});
 rejects([]{parse_json("[[[0]]]",{100,100,1});});rejects([]{parse_json("[1,2,3]",{100,2,10});});
 rejects([]{parse_json("true",{3,10,10});});rejects([]{bounded_integer(j("true"),0,1);});
}
void tag_tests(){
 Tags t;t.register_entity("city.school");t.register_entity("people.alma");t.register_entity("people.bea");
 check(t.grant("city.school","SCHOOL","city"));check(!t.grant("city.school","SCHOOL","second",10));
 check(t.grant("people.alma","ANGRY","people",20));check(t.grant("people.bea","ANGRY","people",15));
 check(t.advance(10).empty());check(t.matches("city.school",{{"SCHOOL"},{},{},false}));
 check(t.find({{"ANGRY"},{},{},false})==std::vector<std::string>{"people.alma","people.bea"});
 check(t.advance(15)==std::vector<std::pair<std::string,std::string>>{{"people.bea","ANGRY"}});
 check(!t.matches("missing"));check(t.revoke("city.school","SCHOOL","city"));check(t.grants()==1);
 check(t.find({{},{"ANGRY"},{},false})==std::vector<std::string>{"people.alma"});
 t.unregister_entity("people.alma");check(t.grants()==0);
 rejects([&]{t.find({});});rejects([&]{t.advance(14);});rejects([&]{t.grant("people.bea","bad","people");});
 rejects([&]{t.register_entity("people.bea");});rejects([&]{t.register_entity("../escape");});
 check(valid_tag("some.mod:ANGRY")&&!valid_tag("Some.mod:ANGRY"));
}
void dependency_tests(){
 check(Version("1.10.0")>Version("1.2.0"));check(Version("123456789012345678901.0.0")>Version("99999999999999999999.0.0"));
 rejects([]{Version("01.0.0");});rejects([]{version_matches(Version("1.2.3"),">=1.0.0 garbage");});
 auto a=manifest("mod.a","1.0.0",R"([{"id":"mod.b","constraint":"<2.0.0"}])");
 auto b=manifest("mod.b","1.1.0"),b2=manifest("mod.b","2.0.0");
 auto selected=resolve_dependencies({a,b,b2},{{"mod.a","*"}});
 check(selected.size()==2&&selected.at("mod.b").version=="1.1.0");
 rejects([&]{resolve_dependencies({a,b2},{{"mod.a","*"}});});
 auto c=manifest("mod.c","1.0.0","[]",R"(["mod.a"])");
 rejects([&]{resolve_dependencies({a,b,c},{{"mod.a","*"},{"mod.c","*"}});});
 auto x=manifest("mod.x","1.0.0",R"([{"id":"mod.y","constraint":"*"}])");
 auto y=manifest("mod.y","1.0.0",R"([{"id":"mod.x","constraint":"*"}])");
 check(resolve_dependencies({x,y},{{"mod.x","*"}}).size()==2);
 rejects([&]{resolve_dependencies({a,b},{{"mod.a","*"}},"0.1.0",1);});
}
void includes_tests(){
 std::map<std::string,std::string> docs{{"world.json",R"({"includes":["a.json","b.json"],"locations":[3]})"},{"a.json",R"({"includes":["b.json"],"locations":[2]})"},{"b.json",R"({"locations":[1]})"}};
 auto read=[&](const std::string& name){return docs.at(name);};
 check(load_documents(read,"world.json",world_groups).at("locations")==j("[1,2,3]"));
 docs["b.json"]=R"({"includes":["world.json"]})";rejects([&]{load_documents(read,"world.json",world_groups);});
 docs["b.json"]=R"({"includes":["../escape.json"]})";rejects([&]{load_documents(read,"world.json",world_groups);});
 docs["b.json"]=R"({"other":[]})";rejects([&]{load_documents(read,"world.json",world_groups);});
}
void world_tests(){
 auto town=j(R"({"locations":[
 {"id":"town.mod.school","world":"harbor","tags":["SCHOOL"],"allow_ambient":true,"capacity":1,"required_character_tags":["STUDENT"],"excluded_character_tags":[]},
 {"id":"town.mod.annex","world":"harbor","tags":["SCHOOL"],"allow_ambient":true,"capacity":1,"required_character_tags":[],"excluded_character_tags":[]},
 {"id":"town.mod.remote","world":"elsewhere","tags":["SCHOOL"],"allow_ambient":true,"capacity":5,"required_character_tags":[],"excluded_character_tags":[]}
 ],"characters":[],"rules":[]})");
 auto people=j(R"({"locations":[],"characters":[
 {"id":"people.mod.alma","world":"harbor","tags":["STUDENT"],"schedule":[{"start":480,"end":720,"priority":1,"selector":{"all_tags":["SCHOOL"]},"days":[0]}]},
 {"id":"people.mod.bea","world":"harbor","tags":[],"schedule":[{"start":480,"end":720,"priority":1,"selector":{"all_tags":["SCHOOL"]},"days":[0]}]}
 ],"rules":[]})");
 WorldData world({{"town.mod",town.as<Json::Object>()},{"people.mod",people.as<Json::Object>()}});
 check(world.can_write_state("people.mod.affection")&&world.can_write_state("town.mod.access"));
 check(!world.can_write_state("host.admin")&&!world.can_write_state("unknown.mod.value"));
 check(world.owner_of("people.mod.alma")=="people.mod");
 Positions previous{{"people.mod.alma","town.mod.school"},{"people.mod.bea","town.mod.annex"}};
 check(world.assignments(previous,{},480,123)==previous);
 auto off=world.assignments(previous,{},720,123);check(!off.at("people.mod.alma")&&!off.at("people.mod.bea"));
 auto busy=world.assignments(previous,{"people.mod.alma"},720,123);check(busy.at("people.mod.alma")=="town.mod.school"&&!busy.at("people.mod.bea"));
 previous["people.mod.alma"]="town.mod.annex";
 auto capacity=world.assignments(previous,{"people.mod.alma"},480,123);
 check(capacity.at("people.mod.alma")=="town.mod.annex"&&!capacity.at("people.mod.bea"));
 check(world.assignments({}, {},1440+480,123).at("people.mod.alma")==std::nullopt);
 world.tags.grant("people.mod.bea","STUDENT","people.mod");
 auto both=world.assignments(previous,{"people.mod.alma"},480,123);check(both.at("people.mod.bea")=="town.mod.school");
 rejects([&]{world.assignments({}, {},-1,0);});
 rejects([&]{WorldData invalid({{"other.mod",town.as<Json::Object>()}});});
}
void mechanics_tests(){
 Tags t;t.register_entity("people.alma");t.grant("people.alma","ANGRY","people");
 auto pred=j(R"({"op":"all","conditions":[{"op":"tags","entity":"$partner","all_tags":["ANGRY"]},{"op":"state_ge","key":"people.affection","value":2}]})");
 check(evaluate_condition(pred,t,{{"people.affection",2}},{{"partner","people.alma"}}));
 check(!evaluate_condition(pred,t,{{"people.affection",2}},{}));
 IntState state{{"people.affection",4}};
 auto act=j(R"([{"op":"add","key":"people.affection","value":2},{"op":"if_ge","key":"people.affection","value":5,"then":[{"op":"set","key":"people.route","value":1}],"else":[]}])");
 auto out=run_actions(state,act);check(out.at("people.affection")==6&&out.at("people.route")==1);
 check(state.at("people.affection")==4&&!state.contains("people.route"));
 rejects([&]{run_actions(state,act,[](auto k){return k!="people.route";});});
 rejects([&]{run_actions({{"people.affection",1000000000}},act);});
 rejects([&]{validate_actions(j(R"([{"op":"if_ge","key":"a","value":1,"then":[],"else":[{"op":"shell","key":"a","value":0}]}])"));});
 check(sha256("abc")=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
 check(valid_pack_name("assets/portrait.PNG")&&!valid_pack_name("../file.json")&&!valid_pack_name("mods/run.exe")&&!valid_pack_name("a\\b.json"));
}
void windows_paths(){
 using dating::detail::windows_vault_path;
 auto p=windows_vault_path(LR"(c:\My Mods\日本語\)");
 check(p.root==LR"(C:\)"&&p.components==std::vector<std::wstring>{L"My Mods",L"日本語"});
 auto q=windows_vault_path(L"D:/games/vault");check(q.root==LR"(D:\)"&&q.components.size()==2);
 for(auto bad:{L"",L"vault",LR"(C:relative)",LR"(C:\)",LR"(\\server\share\vault)",LR"(\\?\C:\vault)",
               LR"(\\.\C:\vault)",LR"(C:\a\..\vault)",LR"(C:\a\.\vault)",LR"(C:\a\\vault)",
               LR"(C:\folder:stream)",LR"(C:\a.\vault)",LR"(C:\a \vault)",LR"(C:\NUL.txt\vault)",
               LR"(C:\CON .txt)",LR"(C:\COM1)",LR"(C:\LPT9)",L"C:\\COM\u00b9",L"C:\\a?b",L"C:\\a|b"})
  rejects([&]{windows_vault_path(bad);});
 std::wstring nul=L"C:\\a";nul.push_back(L'\0');nul+=L"b";rejects([&]{windows_vault_path(nul);});
 rejects([]{windows_vault_path(L"C:\\"+std::wstring(256,L'a'));});
 std::wstring deep=L"C:";for(int n=0;n<65;++n)deep+=L"\\a";rejects([&]{windows_vault_path(deep);});
}

}
int main(){
 try{json_tests();tag_tests();dependency_tests();includes_tests();world_tests();mechanics_tests();windows_paths();std::cout<<checks<<" native assertions passed\n";return 0;}
 catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
