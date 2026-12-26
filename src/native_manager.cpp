#include "dating/manager.hpp"
#include "dating/detail/cli.hpp"
#include <array>
#include <charconv>
#include <iostream>

namespace {
dating::Roots read_roots(){
 std::array<char,4096> buf{};std::string raw;
 while(std::cin){
  std::cin.read(buf.data(),static_cast<std::streamsize>(buf.size()));auto n=static_cast<std::size_t>(std::cin.gcount());
  if(n>65536-raw.size())throw dating::Error("root input budget");
  raw.append(buf.data(),n);
 }
 if(std::cin.bad())throw dating::Error("root input read");
 auto parsed=dating::parse_json(raw,{65536,1024,8});dating::Roots roots;
 for(auto& [id,constraint]:parsed.as<dating::Json::Object>())roots.emplace(id,constraint.as<std::string>());
 return roots;
}
std::int64_t seed_arg(const dating::detail::CliChar* arg){
 auto text=dating::detail::cli_ascii(arg);std::int64_t seed=0;
 auto result=std::from_chars(text.data(),text.data()+text.size(),seed);
 if(result.ec!=std::errc{}||result.ptr!=text.data()+text.size())throw dating::Error("invalid seed");
 return seed;
}
}
DATING_CLI_MAIN{
 using namespace dating;
 try{
  if(argc<3){
   std::cerr<<"usage: dating_manager ROOT list|refresh|active|snapshot|install PACKAGE|pack-install DIRECTORY|versions ID|dependents ID|plan < roots.json|activate START SEED < roots.json\n";
   return 2;
  }
  auto cmd=detail::cli_ascii(argv[2]);
  bool valid=(argc==3&&(cmd=="list"||cmd=="refresh"||cmd=="active"||cmd=="snapshot"||cmd=="plan"))||
             (argc==4&&(cmd=="install"||cmd=="pack-install"||cmd=="versions"||cmd=="dependents"))||
             (argc==5&&cmd=="activate");
  if(!valid)throw Error("invalid manager command");
  ModManager manager(argv[1]);Json result;
  if(cmd=="list")result=installed_summaries(manager.installed());
  else if(cmd=="refresh")result=installed_summaries(manager.refresh());
  else if(cmd=="active")result=manager.active().summary();
  else if(cmd=="snapshot")result=manager.load().snapshot();
  else if(cmd=="plan")result=installed_summaries(manager.plan(read_roots()));
  else if(cmd=="activate")result=manager.activate(read_roots(),detail::cli_ascii(argv[3]),seed_arg(argv[4])).summary();
  else if(cmd=="versions")result=installed_summaries(manager.versions(detail::cli_ascii(argv[3])));
  else if(cmd=="dependents")result=installed_summaries(manager.dependents(detail::cli_ascii(argv[3])));
  else if(cmd=="install")result=manager.install(argv[3]).summary();
  else if(cmd=="pack-install")result=manager.install_directory(argv[3]).summary();
  std::cout<<dump_json(result)<<'\n';return 0;
 }catch(const std::exception& e){std::cerr<<"manager rejected: "<<e.what()<<'\n';return 1;}
}
