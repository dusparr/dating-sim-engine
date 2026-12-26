#include "dating/json.hpp"
#include <charconv>
#include <algorithm>

namespace dating {
const Json* Json::get(std::string_view key) const {
 const auto& o=as<Object>();auto i=o.find(key);return i==o.end()?nullptr:&i->second;
}
const Json& Json::at(std::string_view key) const {
 auto p=get(key);if(!p)throw Error("missing JSON field: "+std::string(key));return *p;
}
namespace {
bool digit(char c){return c>='0'&&c<='9';}
void utf8(std::string& out,std::uint32_t cp){
 if(cp<=0x7f)out+=static_cast<char>(cp);
 else if(cp<=0x7ff){out+=static_cast<char>(0xc0|(cp>>6));out+=static_cast<char>(0x80|(cp&63));}
 else if(cp<=0xffff){out+=static_cast<char>(0xe0|(cp>>12));out+=static_cast<char>(0x80|((cp>>6)&63));out+=static_cast<char>(0x80|(cp&63));}
 else {out+=static_cast<char>(0xf0|(cp>>18));out+=static_cast<char>(0x80|((cp>>12)&63));out+=static_cast<char>(0x80|((cp>>6)&63));out+=static_cast<char>(0x80|(cp&63));}
}
class Parser {
 std::string_view input; JsonLimits lim;std::size_t pos=0,nodes=0;
 [[noreturn]] void fail(const char* why) const {throw Error(std::string(why)+" at byte "+std::to_string(pos));}
 char peek() const{return pos<input.size()?input[pos]:'\0';}
 char take(){if(pos==input.size())fail("unexpected end");return input[pos++];}
 void space(){while(pos<input.size()&&(input[pos]==' '||input[pos]=='\n'||input[pos]=='\r'||input[pos]=='\t'))++pos;}
 bool eat(char c){space();if(pos<input.size()&&input[pos]==c){++pos;return true;}return false;}
 void expect(char c){if(!eat(c))fail("expected delimiter");}
 void literal(std::string_view lit){if(input.substr(pos,lit.size())!=lit)fail("invalid literal");pos+=lit.size();}
 std::uint32_t hex4(){
  std::uint32_t n=0;
  for(int i=0;i<4;++i){char c=take();n<<=4;if(digit(c))n+=c-'0';else if(c>='a'&&c<='f')n+=c-'a'+10;else if(c>='A'&&c<='F')n+=c-'A'+10;else fail("invalid Unicode escape");}
  return n;
 }
 std::string string(){
  expect('"');std::string out;
  for(;;){
   auto c=static_cast<unsigned char>(take());
   if(c=='"')return out;
   if(c<32)fail("unescaped control");
   if(c=='\\'){
    switch(take()){
     case '"':out+='"';break;case '\\':out+='\\';break;case '/':out+='/';break;
     case 'b':out+='\b';break;case 'f':out+='\f';break;case 'n':out+='\n';break;case 'r':out+='\r';break;case 't':out+='\t';break;
     case 'u':{
      auto cp=hex4();if(cp>=0xd800&&cp<=0xdbff){
       if(take()!='\\'||take()!='u')fail("unpaired surrogate");
       auto low=hex4();if(low<0xdc00||low>0xdfff)fail("unpaired surrogate");cp=0x10000+((cp-0xd800)<<10)+(low-0xdc00);
      } else if(cp>=0xdc00&&cp<=0xdfff)fail("unpaired surrogate");
      utf8(out,cp);break;
     }
     default:fail("invalid escape");
    }
   }else if(c<128)out+=static_cast<char>(c);
   else{
    int more=0;std::uint32_t cp=0,min=0;
    if(c>=0xc2&&c<=0xdf){more=1;cp=c&31;min=0x80;}
    else if(c>=0xe0&&c<=0xef){more=2;cp=c&15;min=0x800;}
    else if(c>=0xf0&&c<=0xf4){more=3;cp=c&7;min=0x10000;}
    else fail("invalid UTF-8");
    for(int i=0;i<more;++i){auto next=static_cast<unsigned char>(take());if((next&0xc0)!=0x80)fail("invalid UTF-8");cp=(cp<<6)|(next&63);}
    if(cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))fail("invalid UTF-8");
    utf8(out,cp);
   }
  }
 }
 Json number(){
  auto start=pos;if(peek()=='-')++pos;
  if(peek()=='0'){++pos;if(digit(peek()))fail("leading zero");}
  else{if(!digit(peek()))fail("invalid integer");while(digit(peek()))++pos;}
  if(peek()=='.'||peek()=='e'||peek()=='E')fail("non-integer JSON number");
  std::int64_t n=0;auto s=input.substr(start,pos-start);
  auto r=std::from_chars(s.data(),s.data()+s.size(),n);
  if(r.ec!=std::errc{}||r.ptr!=s.data()+s.size())fail("integer overflow");
  return Json(n);
 }
 Json value(std::size_t depth){
  if(depth>lim.depth||++nodes>lim.nodes)fail("JSON structure budget");
  space();switch(peek()){
   case '"':return Json(string());
   case 'n':literal("null");return Json();
   case 't':literal("true");return Json(true);
   case 'f':literal("false");return Json(false);
   case '[':{
    ++pos;Json::Array a;if(eat(']'))return Json(std::move(a));
    do{a.push_back(value(depth+1));}while(eat(','));expect(']');return Json(std::move(a));
   }
   case '{':{
    ++pos;Json::Object o;if(eat('}'))return Json(std::move(o));
    do{auto k=string();expect(':');auto v=value(depth+1);if(!o.emplace(std::move(k),std::move(v)).second)fail("duplicate key");}while(eat(','));
    expect('}');return Json(std::move(o));
   }
   default:if(peek()=='-'||digit(peek()))return number();fail("invalid JSON value");
  }
 }
public:
 Parser(std::string_view s,JsonLimits l):input(s),lim(l){if(input.size()>lim.bytes||!lim.nodes||lim.depth>128)fail("JSON input budget");}
 Json parse(){auto v=value(0);space();if(pos!=input.size())fail("trailing JSON");return v;}
};
void quote(std::string& out,std::string_view s,bool ascii){
 static constexpr char hex[]="0123456789abcdef";
 auto escape=[&](std::uint32_t cp){out+="\\u";for(int shift=12;shift>=0;shift-=4)out+=hex[(cp>>shift)&15];};
 out+='"';
 for(std::size_t i=0;i<s.size();){
  auto c=static_cast<unsigned char>(s[i++]);
  if(c=='"'||c=='\\'){out+='\\';out+=static_cast<char>(c);}
  else if(c<32){
   if(ascii&&(c=='\b'||c=='\f'||c=='\n'||c=='\r'||c=='\t')){
    out+='\\';out+=c=='\b'?'b':c=='\f'?'f':c=='\n'?'n':c=='\r'?'r':'t';
   }else escape(c);
  }else if(ascii&&c>=127){
   if(c==127){escape(c);continue;}
   unsigned n=0;std::uint32_t cp=0,min=0;
   if(c>=0xc2&&c<=0xdf){n=1;cp=c&31;min=0x80;}
   else if(c>=0xe0&&c<=0xef){n=2;cp=c&15;min=0x800;}
   else if(c>=0xf0&&c<=0xf4){n=3;cp=c&7;min=0x10000;}
   else throw Error("invalid UTF-8 for canonical serialization");
   if(n>s.size()-i)throw Error("truncated UTF-8 for canonical serialization");
   for(unsigned k=0;k<n;++k){auto b=static_cast<unsigned char>(s[i++]);if((b&0xc0)!=0x80)throw Error("invalid UTF-8 for canonical serialization");cp=(cp<<6)|(b&63);}
   if(cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))throw Error("invalid UTF-8 for canonical serialization");
   if(cp<=0xffff)escape(cp);
   else{cp-=0x10000;escape(0xd800|(cp>>10));escape(0xdc00|(cp&1023));}
  }else out+=static_cast<char>(c);
 }
 out+='"';
}
void emit(std::string& out,const Json& j,bool ascii){
 if(j.is<std::nullptr_t>())out+="null";
 else if(j.is<bool>())out+=j.as<bool>()?"true":"false";
 else if(j.is<std::int64_t>())out+=std::to_string(j.as<std::int64_t>());
 else if(j.is<std::string>())quote(out,j.as<std::string>(),ascii);
 else if(j.is<Json::Array>()){out+='[';bool comma=false;for(auto& x:j.as<Json::Array>()){if(comma)out+=',';comma=true;emit(out,x,ascii);}out+=']';}
 else{out+='{';bool comma=false;for(auto& [k,v]:j.as<Json::Object>()){if(comma)out+=',';comma=true;quote(out,k,ascii);out+=':';emit(out,v,ascii);}out+='}';}
}
}
Json parse_json(std::string_view s,JsonLimits l){return Parser(s,l).parse();}
std::string dump_json(const Json& j){std::string s;emit(s,j,false);return s;}
std::string dump_json_ascii(const Json& j){std::string s;emit(s,j,true);return s;}
void fields(const Json& j,std::initializer_list<std::string_view> req,std::initializer_list<std::string_view> opt){
 const auto& o=j.as<Json::Object>();for(auto k:req)if(!o.contains(k))throw Error("missing field: "+std::string(k));
 for(auto& [k,v]:o)if(std::find(req.begin(),req.end(),k)==req.end()&&std::find(opt.begin(),opt.end(),k)==opt.end())throw Error("unexpected field: "+k);
}
std::int64_t bounded_integer(const Json& j,std::int64_t lo,std::int64_t hi){auto v=j.as<std::int64_t>();if(v<lo||v>hi)throw Error("integer range");return v;}
const Json::Array& bounded_array(const Json& j,std::size_t max){auto& a=j.as<Json::Array>();if(a.size()>max)throw Error("array budget");return a;}
}
