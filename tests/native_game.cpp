#include "dating/life.hpp"
#include "dating/detail/cli.hpp"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winioctl.h>
#include <array>
#include <cstring>
#endif
#include <iostream>
#include <fstream>
#include <algorithm>
#include <cstddef>
#include <random>
using namespace dating;
using namespace dating::script;
namespace {
int checks=0;
void check(bool a){++checks;if(!a)throw Error("native gameplay assertion "+std::to_string(checks));}
template<class F>void rejects(F f){++checks;try{f();}catch(const std::exception&){return;}throw Error("expected rejection "+std::to_string(checks));}
Json j(std::string_view s){return parse_json(s);}
const auto allow=[](auto k){return k.starts_with("mine.");};
IntState run(std::string_view code,const IntState& s={}){Fuel f;return Program(code).run(s,f,allow);}
void scripts(){
 check(run(R"(def fact(n):
    if n <= 1:
        return 1
    return n * fact(n - 1)
set_state("mine.x", fact(5)))").at("mine.x")==120);
 check(run(R"(i = 0
while True:
    i += 1
    if i == 3:
        continue
    add_state("mine.x", i)
    if i == 5:
        break)").at("mine.x")==12);
 check(run(R"(m = {"z": 3, "a": 2}
m = put(m, "x", 5)
v = []
for k in m:
    v = append(v, k)
if v[0] == "z" and "x" in m and 2 < m["z"] <= 3:
    set_state("mine.x", m[v[-1]])
)").at("mine.x")==5);
 check(run(R"(if -7 // 3 == -3 and -7 % 3 == 2 and 7 % -3 == -2:
    if len("😀é") == 2 and "😀é"[-2] == "😀":
        set_state("mine.x", 1))").at("mine.x")==1);
 check(run("if False and missing or True:\n    set_state('mine.x', 2)\n").at("mine.x")==2);
 check(run("if [True] == [1] and True != 1 and True in [1]: set_state('mine.x', 3)").at("mine.x")==3);
 check(run("sumv = 0\nfor n in range(4, 0, -1):\n    sumv += n\nset_state('mine.x', sumv)").at("mine.x")==10);
 check(run("x = (\n  1 + 2\n) # multiline\nset_state('mine.x', x)").at("mine.x")==3);
 for(auto code:{"import os","open('x')","eval('x')","__import__('x')","if False:\n    open('x')","x = [1][0].__class__",
                "while True:\n    pass","def f():\n    return f()\nf()","x = [[1]]","x = 1.5","x = 1 ** 2",
                "x = 1000000000 * 1000000000","x = range(257)","x = range(1, 2, 0)","x = 1 // 0",
                "x = [1][-2]","x = 1\nx[0] = 2","x = {'a': 1, 'a': 2}","return 1","break","len = 3",
                "def f(len):\n    pass","x = (1, 2)","x = f'hi'","set_state('host.key', 1)",
                "def f(x=1):\n    pass","for i in [1]:\n    pass\nelse:\n    pass","x = vault_enabled()"})
  rejects([&]{run(code);});
 IntState initial{{"mine.x",5}};rejects([&]{run("set_state('mine.x', 2)\nwhile True:\n    pass",initial);});check(initial.at("mine.x")==5);
 Fuel f(20);Program("for i in range(2):\n    pass").run({},f);rejects([&]{Program("for i in range(4):\n    pass").run({},f);});
 Fuel pure_f;check(Program("def exported(n):\n    return n * 2",Mode::pure).invoke({Value(std::int64_t(4))},pure_f).as<std::int64_t>()==8);
 rejects([]{Program("def exported():\n    return get('mine.x')",Mode::pure);});
 rejects([]{Program("def exported():\n    pass\npass",Mode::pure);});
 rejects([]{Fuel f;Program("set_state('mine.x', 2)").run({},f);});
 rejects([]{Fuel f;Program("def exported():\n    return 1",Mode::pure).invoke({},f,16);});
 rejects([]{Program(std::string(16385,' '));});
 rejects([]{Program(std::string(40,'(')+"1"+std::string(40,')'));});
}
void mutation_smoke(){
 std::mt19937 rng(1307);
 const std::string alphabet="abc0123()[]{}:+-*/%=\"' ,#\n";
 const std::vector<std::string> starts={"set_state('mine.x', 1)", "if True:\n    pass", "for i in range(3):\n    pass", "def f(x):\n    return x + 1\nf(2)"};
 for(int i=0;i<512;++i){
  auto s=starts[rng()%starts.size()];
  for(unsigned n=1+rng()%8;n>0;--n){
   auto pos=rng()%(s.size()+1);
   if(!s.empty()&&pos<s.size()&&rng()%2)s.erase(pos,1);
   else s.insert(s.begin()+static_cast<std::ptrdiff_t>(pos),alphabet[rng()%alphabet.size()]);
  }
  try{(void)run(s);}catch(const Error&){}
 }
 check(true);
}
void dialogues(){
 auto nodes=j(R"JSON([{"id":"hub","text":"Hub","choices":[{"id":"talk","text":"Talk","requires":[],"actions":[],"next":"hub","script":"add_state('mine.x', 1)","branches":[{"condition":{"op":"state_ge","key":"mine.x","value":2},"next":"end"}]}]},{"id":"end","text":"End","choices":[{"id":"leave","text":"Leave","requires":[],"actions":[],"next":null}]}])JSON");
 Dialogue d(nodes,allow);Tags t;Fuel f;
 auto one=d.choose("hub","talk",{},t,{},allow,f);check(one.next=="hub"&&one.state.at("mine.x")==1);
 auto two=d.choose(*one.next,"talk",one.state,t,{},allow,f);check(two.next=="end"&&two.state.at("mine.x")==2);
 auto end=d.choose(*two.next,"leave",two.state,t,{},allow,f);check(!end.next);
 rejects([&]{d.choose("hub","leave",{},t,{},allow,f);});
 auto invalid=nodes;std::get<Json::Array>(invalid.value).pop_back();rejects([&]{Dialogue bad(invalid,allow);});
}
std::map<std::string,Json::Object,std::less<>> fixture(bool bad=false){
 auto content=j(R"JSON({"locations":[{"id":"mine.school","world":"town","tags":["SCHOOL"],"allow_ambient":true,"capacity":10,"required_character_tags":[],"excluded_character_tags":[]}],"characters":[{"id":"mine.player","world":"town","tags":["PLAYER"],"schedule":[]},{"id":"mine.partner","world":"town","tags":["ADULT"],"schedule":[]},{"id":"mine.reactor","world":"town","tags":["ANGRY"],"schedule":[]}],"rules":[
 {"id":"mine.react","trigger":"conversation.choice","priority":10,"scope":"nearby","condition":{"op":"tags","entity":"$nearby","all_tags":["ANGRY"]},"effects":[{"op":"action","actor":"$nearby","target":"$player","capability":"slap"},{"op":"grant_tag","entity":"$player","tag":"SURPRISED","duration":2},{"op":"interrupt","actor":"$nearby","target":"$player","activity":"$activity","kind":"argument","policy":"suspend"}],"script":"add_state('mine.reactions', 1)"},
 {"id":"mine.chain","trigger":"tag.added","priority":1,"scope":"context","condition":{"op":"tags","entity":"$entity","all_tags":["SURPRISED"]},"effects":[],"script":"add_state('mine.chain_count', 1)"}
 ]})JSON");
 if(bad){auto& rules=std::get<Json::Array>(std::get<Json::Object>(content.value).at("rules").value);std::get<Json::Object>(rules[1].value).at("script")=Json("add_state('mine.chain_count', 1)\nwhile True:\n    pass");}
 return {{"mine",content.as<Json::Object>()}};
}
RuntimeWorld make(bool bad=false){
 RuntimeWorld w(fixture(bad));for(auto& [id,c]:w.data.characters)w.positions[id]="mine.school";
 w.start({"talk","conversation",{"mine.player","mine.partner"},true},{"TALKING"});return w;
}
void reactions(){
 auto w=make();ScriptContext c{{"player",Value("mine.player")},{"activity",Value("talk")}};
 auto trace=w.dispatch("conversation.choice",c);check(trace.size()==4);
 check(w.state.at("mine.reactions")==1&&w.state.at("mine.chain_count")==1);
 check(w.data.tags.matches("mine.player",{{"SURPRISED"},{},{},false}));check(w.suspended.contains("talk")&&w.active.contains("runtime.activity.1"));
 w.finish("runtime.activity.1");w.resume("talk");check(w.active.contains("talk")&&!w.suspended.contains("talk"));
 auto expired=w.advance(2,{"mine.reactor"});check(expired.size()==1&&!w.data.tags.matches("mine.player",{{"SURPRISED"},{},{},false}));
 auto fail=make(true);rejects([&]{fail.dispatch("conversation.choice",c);});
 check(fail.state.empty()&&fail.active.contains("talk")&&fail.suspended.empty()&&!fail.data.tags.matches("mine.player",{{"SURPRISED"},{},{},false}));
}


#ifdef _WIN32
// Windows-native adversarial fixture: a directory junction can be created
// without Developer Mode or the file-symlink privilege on ordinary NTFS.
class TestJunction{
 std::filesystem::path path_;
public:
 TestJunction(const std::filesystem::path& link,const std::filesystem::path& target):path_(link){
  auto print=target.wstring(),substitute=L"\\??\\"+print;
  struct Buffer{
   DWORD tag;
   WORD length,reserved,substitute_offset,substitute_length,print_offset,print_length;
   std::array<wchar_t,4096> names;
  } buffer{};
  static_assert(offsetof(Buffer,names)==16);
  auto bytes=(substitute.size()+1+print.size()+1)*sizeof(wchar_t);
  if(bytes>sizeof(buffer.names))throw Error("test junction path budget");
  buffer.tag=IO_REPARSE_TAG_MOUNT_POINT;buffer.length=static_cast<WORD>(8+bytes);
  buffer.substitute_length=static_cast<WORD>(substitute.size()*sizeof(wchar_t));
  buffer.print_offset=static_cast<WORD>((substitute.size()+1)*sizeof(wchar_t));
  buffer.print_length=static_cast<WORD>(print.size()*sizeof(wchar_t));
  std::copy(substitute.begin(),substitute.end(),buffer.names.begin());
  std::copy(print.begin(),print.end(),buffer.names.begin()+static_cast<std::ptrdiff_t>(substitute.size()+1));
  if(!CreateDirectoryW(link.c_str(),nullptr))throw Error("test junction mkdir");
  HANDLE h=CreateFileW(link.c_str(),GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_BACKUP_SEMANTICS,nullptr);
  DWORD returned=0;
  const bool made=h!=INVALID_HANDLE_VALUE&&DeviceIoControl(h,FSCTL_SET_REPARSE_POINT,&buffer,
                   static_cast<DWORD>(offsetof(Buffer,names)+bytes),nullptr,0,&returned,nullptr);
  if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);
  if(!made){RemoveDirectoryW(link.c_str());throw Error("test junction creation failed (requires local NTFS/ReFS)");}
 }
 ~TestJunction(){(void)RemoveDirectoryW(path_.c_str());}
 TestJunction(const TestJunction&)=delete;TestJunction& operator=(const TestJunction&)=delete;
};
void windows_vault_files(const std::filesystem::path& folder){
 auto outside=folder/L"outside";std::filesystem::create_directory(outside);
 auto child=outside/L"child";std::filesystem::create_directory(child);
 auto link=folder/L"junction";
 {
  TestJunction junction(link,outside);
  rejects([&]{DataVault v(link);});
  rejects([&]{DataVault v(link/L"child");});
  check(std::filesystem::is_empty(child));
 }
 auto approved=folder/L"replacement-target",moved=folder/L"replacement-original";
 std::filesystem::create_directory(approved);DataVault old(approved);
 std::filesystem::rename(approved,moved);
 {
  TestJunction junction(approved,outside);
  rejects([&]{old.read();});rejects([&]{old.write({{"mine.bad",Json(true)}},{});});
  check(std::filesystem::is_empty(child)&&!std::filesystem::exists(outside/L".dating-sim-mod-data.json"));
 }
 auto unicode=folder/L"vault-日本語";std::filesystem::create_directory(unicode);DataVault uv(unicode);
 check(uv.read().empty());
 auto next=j(R"({"mine.unicode":"é😀"})").as<Json::Object>();uv.write(next,{});check(uv.read()==next);
 auto file=unicode/L".dating-sim-mod-data.json";
 std::filesystem::remove(file);std::filesystem::create_directory(file);
 rejects([&]{uv.read();});rejects([&]{uv.write(next,{});});
 std::filesystem::remove(file);
 {std::ofstream raw(file,std::ios::binary);raw<<"invalid";}
 rejects([&]{uv.read();});rejects([&]{uv.write(next,{});});
 check(std::filesystem::file_size(file)==7);
 std::cout<<"Windows junction, redirected approval, Unicode path and malformed target checks passed\n";
}
#endif

void vault_files(const std::filesystem::path& folder){
 if(!DataVault::supported())return;
 DataVault vault(folder);auto initial=vault.read();
 check(initial==j(R"({"mine.initial":3,"mine.unicode":"é"})").as<Json::Object>());
 auto next=initial;next["mine.native"]=Json(std::int64_t(7));vault.write(next,initial);check(vault.read()==next);
 rejects([&]{vault.write(initial,initial);});check(vault.read()==next);
 rejects([&]{validate_vault(j(R"({"../bad":1})").as<Json::Object>());});
 rejects([&]{vault_value(j("[[1]]"));});rejects([&]{vault_value(Json(std::string(1025,'x')));});
 Json::Object oversized;for(int i=0;i<257;++i)oversized.emplace("mine.k"+std::to_string(i),Json(std::int64_t(0)));
 rejects([&]{validate_vault(oversized);});
 auto linked=folder/"linked";std::filesystem::create_directory(linked);DataVault another(linked);
 auto original=folder/".dating-sim-mod-data.json", target=linked/".dating-sim-mod-data.json";
#ifdef _WIN32
 std::error_code link_error;std::filesystem::create_symlink(original,target,link_error);
 if(!link_error){rejects([&]{another.read();});rejects([&]{another.write({},{});});std::filesystem::remove(target);}
 else if(link_error.value()==ERROR_PRIVILEGE_NOT_HELD||link_error.value()==ERROR_ACCESS_DENIED||link_error.value()==ERROR_NOT_SUPPORTED||link_error==std::errc::permission_denied)
  std::cout<<"Windows file-symlink test skipped: creation not authorized; junction tests remain mandatory\n";
 else throw Error("unexpected Windows symlink fixture error");
#else
 std::filesystem::create_symlink(original,target);rejects([&]{another.read();});rejects([&]{another.write({},{});});
 std::filesystem::remove(target);
#endif
 std::filesystem::create_hard_link(original,target);rejects([&]{another.read();});rejects([&]{another.write({},{});});
 std::filesystem::remove(target);check(vault.read()==next);
 auto moved=folder/"moved";std::filesystem::rename(linked,moved);std::filesystem::create_directory(linked);
 rejects([&]{another.read();});rejects([&]{another.write({},{});});
#ifdef _WIN32
 windows_vault_files(folder);
#endif
}
Json& activity(ProfileContent& p,std::string_view id){
 auto& rows=std::get<Json::Array>(p.life.at("sample.social").at("activities").value);
 for(auto& a:rows)if(a.at("id").as<std::string>()==id)return a;
 throw Error("fixture missing activity");
}
void packed_extended(ProfileContent p,const std::optional<std::filesystem::path>& folder){
 const std::string player="sample.people.player",alma="sample.people.alma",bea="sample.people.bea",
  token="sample.social.practice_token",aff="sample.social.affection";
 auto trip=j(R"({"op":"travel","route":"sample.town.station_campus"})"),chat=j(R"({"op":"start","activity":"sample.social.chat","partner":"sample.people.alma"})"),
  rings=j(R"({"op":"start","activity":"sample.social.play_rings","partner":"sample.people.alma"})"),steady=j(R"({"op":"choose","choice":"steady"})");
 // Whole-command rollback across integer state, stats, relationships, inventory,
 // activity registration and explicitly authorized vault data.
 auto failing=p;
 std::get<Json::Object>(activity(failing,"sample.social.chat").value)["on_start"]=Json(
  "set_stat('sample.people.bea', 'sample.social.energy', 55)\n"
  "add_relation('sample.people.bea', 'sample.people.alma', 'sample.social.affection', 7)\n"
  "add_item('sample.people.bea', 'sample.social.practice_token', 2)\n"
  "vault_write('other.mod.shared', 42)\n"
  "set_state('sample.people.counter', 7)\n"
  "set_state('host.forbidden', 1)");
 LifeGame bad(failing,"sample.people.harbor");bad.enable_vault({});bad.command(trip);
 auto before=bad.snapshot();auto vault_before=bad.vault_snapshot();auto count=bad.journal().size();
 rejects([&]{bad.command(chat);});check(bad.snapshot()==before&&bad.vault_snapshot()==vault_before&&bad.journal().size()==count);
 check(bad.stat(bea,"sample.social.energy")==Json(std::int64_t(100))&&bad.relation(bea,alma,aff)==0&&bad.item_count(bea,token)==0);
 // Same cross-character, cross-mod writes must succeed when keys and definitions are valid.
 auto good=failing;auto& source=std::get<Json::Object>(activity(good,"sample.social.chat").value).at("on_start");
 auto code=source.as<std::string>();code.erase(code.rfind('\n'));source=Json(code);
 LifeGame approved(good,"sample.people.harbor");approved.enable_vault({});approved.command(trip);approved.command(chat);
 check(approved.stat(bea,"sample.social.energy")==Json(std::int64_t(55))&&approved.relation(bea,alma,aff)==7&&approved.item_count(bea,token)==2);
 check(approved.world.state.at("sample.people.counter")==7&&approved.vault_snapshot()->at("other.mod.shared")==Json(std::int64_t(42)));
 LifeGame denied(good,"sample.people.harbor");denied.command(trip);auto noauth=denied.snapshot();rejects([&]{denied.command(chat);});
 check(denied.snapshot()==noauth&&!denied.vault_snapshot());rejects([&]{denied.enable_vault({});});
 // A failing completion must retain the minigame round/variables/RNG and avoid rewards.
 auto mini_fail=p;std::get<Json::Object>(activity(mini_fail,"sample.social.play_rings").value)["on_complete"]=Json(
  "add_item(context('player'), 'sample.social.practice_token', 1)\n"
  "vault_write('sample.social.test', 1)\n"
  "set_stat(context('player'), 'sample.social.energy', -1)");
 LifeGame mini_bad(mini_fail,"sample.people.harbor");mini_bad.enable_vault({});mini_bad.command(trip);mini_bad.command(rings);mini_bad.command(steady);mini_bad.command(steady);
 auto mini_before=mini_bad.snapshot();rejects([&]{mini_bad.command(steady);});check(mini_bad.snapshot()==mini_before&&mini_bad.vault_snapshot()->empty()&&mini_bad.item_count(player,token)==0);
 // Export dependency denial after package identity has been established by the host.
 auto no_dep=p;no_dep.manifests.at("sample.social").dependencies.clear();LifeGame dep(no_dep,"sample.people.harbor");
 dep.command(trip);dep.command(rings);auto dep_before=dep.snapshot();rejects([&]{dep.command(steady);});check(dep.snapshot()==dep_before);
 // End-to-end approved in-memory staging and explicit POSIX flush: no implicit I/O during commands.
 if(folder&&DataVault::supported()){
  DataVault vault(*folder);auto initial=vault.read();LifeGame ready(p,"sample.people.harbor");ready.enable_vault(initial);
  ready.command(trip);ready.command(rings);for(int i=0;i<3;++i)ready.command(steady);
  check(ready.vault_snapshot()->at("sample.social.festival_wins")==Json(std::int64_t(1))&&ready.item_count(player,token)==1);
  check(vault.read()==initial);vault.write(*ready.vault_snapshot(),initial);check(vault.read()==*ready.vault_snapshot());
 }
}

void save_tests(Pack& pack){
 auto g=LifeGame::from_pack(pack,"sample.people.harbor",17);
 g.enable_vault({{"mine.initial",Json(std::int64_t(2))}});
 g.command(j(R"({"op":"travel","route":"sample.town.station_campus"})"));
 g.command(j(R"({"op":"start","activity":"sample.social.play_rings","partner":"sample.people.alma"})"));
 g.command(j(R"({"op":"choose","choice":"steady"})"));
 auto raw=g.save();rejects([&]{LifeGame::restore(pack,raw);});
 auto restored=LifeGame::restore(pack,raw,true);
 check(restored.snapshot()==g.snapshot()&&restored.vault_snapshot()==g.vault_snapshot()&&restored.fingerprint()==g.fingerprint());
 for(int i=0;i<2;++i){g.command(j(R"({"op":"choose","choice":"steady"})"));restored.command(j(R"({"op":"choose","choice":"steady"})"));}
 check(restored.snapshot()==g.snapshot()&&restored.vault_snapshot()==g.vault_snapshot()&&restored.save()==g.save());
 check(restored.vault_snapshot()->at("sample.social.festival_wins")==Json(std::int64_t(1)));
 auto tampered=j(raw);std::get<Json::Object>(tampered.value).at("fingerprint")=Json(std::string(64,'0'));
 rejects([&]{LifeGame::restore(pack,dump_json(tampered),true);});
 auto malicious=j(raw);std::get<Json::Object>(malicious.value).at("journal")=j(R"([{"op":"__dict__","args":{}}])");
 rejects([&]{LifeGame::restore(pack,dump_json(malicious),true);});
}
void packed(const std::filesystem::path& path,const std::optional<std::filesystem::path>& folder){
 Pack p(path);auto profile=load_profile(p);validate_assets(profile,p);
 LifeGame g(profile,"sample.people.harbor");auto before=g.snapshot();rejects([&]{g.command(j(R"({"op":"travel","route":"sample.town.cafe_park"})"));});
 check(g.snapshot()==before&&g.journal().empty());
 g.command(j(R"({"op":"travel","route":"sample.town.station_campus"})"));
 g.command(j(R"({"op":"start","activity":"sample.social.chat","partner":"sample.people.alma"})"));
 auto midway=g.snapshot();auto size=g.journal().size();rejects([&]{g.command(j(R"({"op":"choose","choice":"unavailable"})"));});
 check(g.snapshot()==midway&&g.journal().size()==size);
 g.command(j(R"({"op":"choose","choice":"kind"})"));check(g.relation("sample.people.alma",g.player,"sample.social.affection")==5);
 check(g.world.data.tags.matches(LifeGame::relation_entity("sample.people.alma",g.player),{{"FRIENDLY"},{},{},false}));
 packed_extended(profile,folder);
 save_tests(p);
}
}
DATING_CLI_MAIN{
 try{scripts();mutation_smoke();dialogues();reactions();if(argc>=2){std::optional<std::filesystem::path> folder;if(argc==3){folder=argv[2];vault_files(*folder);}packed(argv[1],folder);}std::cout<<checks<<" native gameplay assertions passed\n";return 0;}
 catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
