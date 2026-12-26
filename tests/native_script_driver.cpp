#include "dating/script.hpp"
#include <array>
#include <iostream>
int main(){
 using namespace dating;using namespace dating::script;
 try{
  std::string raw;std::array<char,4096> buffer{};
  while(std::cin){std::cin.read(buffer.data(),buffer.size());auto n=static_cast<std::size_t>(std::cin.gcount());if(n>65536-raw.size())throw Error("script fixture budget");raw.append(buffer.data(),n);}
  auto j=parse_json(raw);fields(j,{"source"},{"state","context","pure_args","fuel","write"});
  Fuel fuel(j.get("fuel")?static_cast<std::size_t>(bounded_integer(j.at("fuel"),1,fuel_limit)):fuel_limit);
  auto& source=j.at("source").as<std::string>();
  if(auto p=j.get("pure_args")){
   Value::List args;for(auto& a:bounded_array(*p,8))args.push_back(Value::from_json(a));
   std::cout<<dump_json(Program(source,Mode::pure).invoke(args,fuel).to_json())<<'\n';return 0;
  }
  IntState state;ScriptContext ctx;
  if(auto p=j.get("state"))for(auto& [k,v]:p->as<Json::Object>())state.emplace(k,bounded_integer(v,-integer_limit,integer_limit));
  if(auto p=j.get("context"))for(auto& [k,v]:p->as<Json::Object>())ctx.emplace(k,Value::from_json(v));
  bool write=j.get("write")?j.at("write").as<bool>():true;
  Tags tags;tags.register_entity("mine.person");tags.grant("mine.person","ADULT","mine");
  auto result=Program(source).run(state,fuel,[&](auto k){return write&&k.starts_with("mine.");},&tags,ctx);
  Json::Object out;for(auto& [k,v]:result)out.emplace(k,Json(v));
  std::cout<<dump_json(Json(std::move(out)))<<'\n';return 0;
 }catch(const std::exception& e){std::cerr<<"script rejected: "<<e.what()<<'\n';return 1;}
}
