#include "dating/manager.hpp"
#include "dating/detail/cli.hpp"
#include "dating/vault.hpp"
#include <algorithm>
#include <iostream>

namespace {
int checks=0;
void check(bool v){++checks;if(!v)throw dating::Error("native save host assertion "+std::to_string(checks));}
template<class F> void rejects(F f){++checks;try{f();}catch(const std::exception&){return;}throw dating::Error("expected save host rejection "+std::to_string(checks));}
}
DATING_CLI_MAIN{
 using namespace dating;
 try{
  if(argc!=3)throw Error("native_save_host_test LIBRARY APPROVED_VAULT");
  ModManager manager(argv[1]);
  auto active=manager.activate({{"sample.social","*"}},"sample.people.harbor",0);
  auto game=manager.load();
  DataVault vault(argv[2]);Json::Object initial{{"test.initial",Json(std::int64_t(3))}};
  vault.write(initial,{});game.enable_vault(vault.read());
  game.command(parse_json(R"({"op":"travel","route":"sample.town.station_campus"})"));
  game.command(parse_json(R"({"op":"start","activity":"sample.social.play_rings","partner":"sample.people.alma"})"));
  for(int i=0;i<3;++i)game.command(parse_json(R"({"op":"choose","choice":"steady"})"));
  check(game.vault_snapshot()->at("sample.social.festival_wins")==Json(std::int64_t(1)));
  check(vault.read()==initial);
  auto saved=manager.save_game("authorized_host",active.digest,game);
  check(saved.profile==active.digest&&valid_digest(saved.digest));
  check(vault.read()==initial);
  rejects([&]{manager.restore_save(saved.name);});
  auto restored=manager.restore_save(saved.name,true);
  check(restored.snapshot()==game.snapshot()&&restored.vault_snapshot()==game.vault_snapshot());
  check(restored.save()==game.save()&&manager.export_save(saved.name)==game.save());
  check(vault.read()==initial);
  rejects([&]{manager.import_save("unauthorized_copy",active.digest,game.save());});
  auto slots=manager.saves();
  check(std::any_of(slots.begin(),slots.end(),[&](const auto& slot){return slot.name==saved.name&&slot.digest==saved.digest;})&&
        std::none_of(slots.begin(),slots.end(),[](const auto& slot){return slot.name=="unauthorized_copy";}));
  check(manager.active().digest==active.digest);
  std::cout<<checks<<" native authorized save host assertions passed without implicit vault writes\n";
  return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
