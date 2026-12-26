#include "dating/script.hpp"
#include <algorithm>

namespace dating::script {
namespace {
std::vector<std::size_t> offsets(std::string_view s){
 std::vector<std::size_t> out;
 for(std::size_t i=0;i<s.size();){
  out.push_back(i);auto c=static_cast<unsigned char>(s[i++]);unsigned n=0;std::uint32_t cp=0,min=0;
  if(c<0x80)continue;
  if(c>=0xc2&&c<=0xdf){n=1;cp=c&31;min=0x80;}
  else if(c>=0xe0&&c<=0xef){n=2;cp=c&15;min=0x800;}
  else if(c>=0xf0&&c<=0xf4){n=3;cp=c&7;min=0x10000;}
  else throw Error("script UTF-8");
  if(n>s.size()-i)throw Error("script UTF-8");
  for(unsigned j=0;j<n;++j){auto b=static_cast<unsigned char>(s[i++]);if((b&0xc0)!=0x80)throw Error("script UTF-8");cp=(cp<<6)|(b&63);}
  if(cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))throw Error("script UTF-8");
 }
 out.push_back(s.size());return out;
}
bool letter(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z');}
bool digit(char c){return c>='0'&&c<='9';}
bool nested_equal(const Value& a,const Value& b){
 // Python's scalar equality inside a sequence/map allows bool/int equivalence.
 if(a.is<bool>()&&b.is<std::int64_t>())return static_cast<std::int64_t>(a.as<bool>())==b.as<std::int64_t>();
 if(b.is<bool>()&&a.is<std::int64_t>())return static_cast<std::int64_t>(b.as<bool>())==a.as<std::int64_t>();
 return a==b;
}
}
std::size_t unicode_length(std::string_view s){return offsets(s).size()-1;}
bool valid_name(std::string_view s){
 return !s.empty()&&s.size()<=64&&letter(s.front())&&s.find("__")==std::string_view::npos&&
 std::all_of(s.begin(),s.end(),[](char c){return letter(c)||digit(c)||c=='_';});
}
Value::Value(bool v):data_(std::make_shared<const Data>(v)){}
Value::Value(std::int64_t v){
 if(v<-integer_limit||v>integer_limit)throw Error("script integer range");
 data_=std::make_shared<const Data>(v);
}
Value::Value(std::string v){
 if(v.size()>4*string_limit||unicode_length(v)>string_limit)throw Error("script string budget");
 data_=std::make_shared<const Data>(std::move(v));
}
Value::Value(List v){
 if(v.size()>collection_limit||std::any_of(v.begin(),v.end(),[](auto& e){return !e.scalar();}))throw Error("script flat list budget");
 data_=std::make_shared<const Data>(std::move(v));
}
Value::Value(Map v){
 if(v.size()>collection_limit)throw Error("script map budget");
 std::set<std::string> keys;
 for(auto& [k,e]:v)if(k.size()>4*string_limit||unicode_length(k)>string_limit||!keys.insert(k).second||!e.scalar())throw Error("script flat map keys/values");
 data_=std::make_shared<const Data>(std::move(v));
}
bool Value::scalar() const{return is<bool>()||is<std::int64_t>()||is<std::string>();}
bool Value::truth() const{
 if(is<bool>())return as<bool>();
 if(is<std::int64_t>())return as<std::int64_t>()!=0;
 return length()!=0;
}
std::size_t Value::length() const{
 if(is<std::string>())return unicode_length(as<std::string>());
 if(is<List>())return as<List>().size();
 if(is<Map>())return as<Map>().size();
 throw Error("script sequence required");
}
std::size_t Value::weight() const{return is<std::string>()?std::max<std::size_t>(1,length()):is<List>()||is<Map>()?std::max<std::size_t>(1,length()):1;}
Value Value::index(const Value& key) const{
 if(is<Map>()){
  for(auto& [k,v]:as<Map>())if(k==key.as<std::string>())return v;
  throw Error("script map index");
 }
 auto n=key.as<std::int64_t>();auto len=static_cast<std::int64_t>(length());
 if(n<0)n+=len;
 if(n<0||n>=len)throw Error("script index range");
 if(is<List>())return as<List>()[static_cast<std::size_t>(n)];
 auto& s=as<std::string>();auto p=offsets(s);return Value(s.substr(p[n],p[n+1]-p[n]));
}
Value::List Value::iterate() const{
 if(is<List>())return as<List>();
 List out;
 if(is<Map>()){for(auto& [k,v]:as<Map>())out.emplace_back(k);}
 else if(is<std::string>()){auto& s=as<std::string>();auto p=offsets(s);for(std::size_t i=1;i<p.size();++i)out.emplace_back(s.substr(p[i-1],p[i]-p[i-1]));}
 else throw Error("script for requires sequence");
 return out;
}
bool Value::operator==(const Value& b) const{
 if(!same_type(b))return false;
 if(is<List>()){
  auto& a=as<List>();auto& x=b.as<List>();
  return a.size()==x.size()&&std::equal(a.begin(),a.end(),x.begin(),nested_equal);
 }
 if(is<Map>()){
  auto& a=as<Map>();auto& x=b.as<Map>();if(a.size()!=x.size())return false;
  for(auto& [k,v]:a){
   auto p=std::find_if(x.begin(),x.end(),[&](auto& e){return e.first==k;});
   if(p==x.end()||!nested_equal(v,p->second))return false;
  }
  return true;
 }
 if(is<bool>())return as<bool>()==b.as<bool>();
 if(is<std::int64_t>())return as<std::int64_t>()==b.as<std::int64_t>();
 return as<std::string>()==b.as<std::string>();
}
Value Value::from_json(const Json& j){
 if(j.is<bool>())return Value(j.as<bool>());
 if(j.is<std::string>())return Value(j.as<std::string>());
 if(j.is<std::int64_t>())return Value(j.as<std::int64_t>());
 if(j.is<Json::Array>()){
  List a;for(auto& x:bounded_array(j,collection_limit)){
   if(x.is<Json::Array>()||x.is<Json::Object>())throw Error("nested script list");
   a.push_back(from_json(x));
  }
  return Value(std::move(a));
 }
 if(j.is<Json::Object>()){
  if(j.as<Json::Object>().size()>collection_limit)throw Error("script map budget");
  Map a;for(auto& [k,v]:j.as<Json::Object>()){
   if(v.is<Json::Array>()||v.is<Json::Object>())throw Error("nested script map");
   a.emplace_back(k,from_json(v));
  }
  return Value(std::move(a));
 }
 throw Error("script scalar required");
}
Json Value::to_json() const{
 if(is<bool>())return Json(as<bool>());
 if(is<std::int64_t>())return Json(as<std::int64_t>());
 if(is<std::string>())return Json(as<std::string>());
 if(is<List>()){Json::Array a;for(auto& v:as<List>())a.push_back(v.to_json());return Json(std::move(a));}
 Json::Object a;for(auto& [k,v]:as<Map>())a.emplace(k,v.to_json());return Json(std::move(a));
}
Fuel::Fuel(std::size_t n):remaining_(n){if(!n||n>fuel_limit)throw Error("script fuel range");}
void Fuel::spend(std::size_t n){if(n>remaining_){remaining_=0;throw Error("script fuel exhausted");}remaining_-=n;}
const std::set<std::string,std::less<>>& life_names(){
 static const std::set<std::string,std::less<>> names={
  "get_stat","set_stat","add_stat","get_relation","set_relation","add_relation","item_count","add_item","transfer_item","inventory","characters_at","find_characters","location_of","game_tick","call_export","random_int","game_get","game_set","game_finish","vault_enabled","vault_read","vault_write","vault_delete"};
 return names;
}
}
