#include "dating/world.hpp"
#include "dating/detail/cli.hpp"
#include <iostream>
#include <charconv>
namespace {
std::int64_t integer_arg(const dating::detail::CliChar* p){
 auto v=dating::detail::cli_ascii(p);std::int64_t n=0;auto r=std::from_chars(v.data(),v.data()+v.size(),n);
 if(r.ec!=std::errc{}||r.ptr!=v.data()+v.size())throw dating::Error("integer argument");
 return n;
}
}
DATING_CLI_MAIN{
 using namespace dating;
 try{
  if(argc==3&&detail::cli_flag(argv[1],"--verify")){
   Pack pack(argv[2]);pack.verify();
   std::cout<<dump_json(Json(Json::Object{{"kind",Json(pack.kind())},{"entries",Json(static_cast<std::int64_t>(pack.entries().size()))}}))<<'\n';
   return 0;
  }
  if(argc!=2&&argc!=4){std::cerr<<"usage: dating_inspect profile.dspack [tick seed] | --verify package\n";return 2;}
  auto tick=argc==4?integer_arg(argv[2]):0;auto seed=argc==4?integer_arg(argv[3]):0;
  Pack pack(argv[1]);auto profile=load_profile(pack);WorldData world(profile.world);
  Json::Object manifests,counts,positions;
  for(auto& [k,m]:profile.manifests)manifests.emplace(k,Json(m.version));
  for(auto& k:life_groups){std::int64_t n=0;for(auto& [mod,d]:profile.life)n+=static_cast<std::int64_t>(d.at(k).as<Json::Array>().size());counts.emplace(k,Json(n));}
  for(auto& [id,loc]:world.assignments({}, {},tick,seed))positions.emplace(id,loc?Json(*loc):Json());
  std::cout<<dump_json(Json(Json::Object{{"mods",Json(std::move(manifests))},{"life_counts",Json(std::move(counts))},
   {"characters",Json(static_cast<std::int64_t>(world.characters.size()))},{"locations",Json(static_cast<std::int64_t>(world.locations.size()))},
   {"positions",Json(std::move(positions))}}))<<'\n';
  return 0;
 }catch(const std::exception& e){std::cerr<<"inspection rejected: "<<e.what()<<'\n';return 1;}
}
