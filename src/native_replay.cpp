#include "dating/life.hpp"
#include "dating/detail/cli.hpp"
#include <array>
#include <charconv>
#include <iostream>

DATING_CLI_MAIN{
 using namespace dating;
 try{
  bool restoring=argc==3&&detail::cli_flag(argv[2],"--restore");
  bool saving=argc==5&&detail::cli_flag(argv[4],"--save");
  if(!restoring&&!saving&&argc!=4){std::cerr<<"usage: dating_replay profile.dspack start-id seed [--save] < commands.json | dating_replay profile.dspack --restore < save.json\n";return 2;}
  std::string raw;std::array<char,65536> buf{};
  while(std::cin){std::cin.read(buf.data(),buf.size());auto n=static_cast<std::size_t>(std::cin.gcount());if(n>2u*1024u*1024u-raw.size())throw Error("replay input budget");raw.append(buf.data(),n);}
  if(std::cin.bad())throw Error("replay input error");
  Pack pack(argv[1]);
  if(restoring){auto game=LifeGame::restore(pack,raw);std::cout<<dump_json(game.snapshot())<<'\n';return 0;}
  std::int64_t seed=0;auto arg=detail::cli_ascii(argv[3]);auto r=std::from_chars(arg.data(),arg.data()+arg.size(),seed);
  if(r.ec!=std::errc{}||r.ptr!=arg.data()+arg.size())throw Error("invalid seed");
  auto commands=parse_json(raw);auto& list=bounded_array(commands,1024);auto game=LifeGame::from_pack(pack,detail::cli_ascii(argv[2]),seed);
  std::size_t output=0;
  auto emit=[&]{auto line=dump_json(game.snapshot());if(line.size()+1>64u*1024u*1024u-output)throw Error("replay output budget");output+=line.size()+1;std::cout<<line<<'\n';};
  if(!saving)emit();
  for(auto& c:list){game.command(c);if(!saving)emit();}
  if(saving)std::cout<<game.save()<<'\n';
  return 0;
 }catch(const std::exception& e){std::cerr<<"replay rejected: "<<e.what()<<'\n';return 1;}
}
