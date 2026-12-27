// Separate, trusted data-only worker. No paths, resource loaders, or network APIs.
#include "dating/json.hpp"
#include <openssl/evp.h>
#include <zlib.h>
#include <iostream>
#include <algorithm>
#include <vector>
#include <cstring>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/resource.h>
#endif
using namespace dating;
namespace {
constexpr std::size_t cap=4u*1024u*1024u;
void limits(){
#ifdef _WIN32
 auto job=CreateJobObjectW(nullptr,nullptr);if(!job)throw Error("decoder job");
 JOBOBJECT_EXTENDED_LIMIT_INFORMATION v{};
 v.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_PROCESS_MEMORY|JOB_OBJECT_LIMIT_ACTIVE_PROCESS|JOB_OBJECT_LIMIT_PROCESS_TIME;
 v.BasicLimitInformation.ActiveProcessLimit=1;
 v.BasicLimitInformation.PerProcessUserTimeLimit.QuadPart=5LL*10000000;
 v.ProcessMemoryLimit=256u*1024u*1024u;
 if(!SetInformationJobObject(job,JobObjectExtendedLimitInformation,&v,sizeof(v))||!AssignProcessToJobObject(job,GetCurrentProcess())){CloseHandle(job);throw Error("decoder job limits");}
 // Keep the job handle until process exit.
#else
 auto limit=[](int kind,rlim_t n){rlimit r{n,n};if(setrlimit(kind,&r)!=0)throw Error("decoder process limits");};
 limit(RLIMIT_AS,256u*1024u*1024u);limit(RLIMIT_CPU,5);limit(RLIMIT_CORE,0);limit(RLIMIT_FSIZE,0);
#endif
}
using Bytes=std::vector<unsigned char>;
std::string base64(const Bytes& b){std::string s(4*((b.size()+2)/3)+1,'\0');int n=EVP_EncodeBlock(reinterpret_cast<unsigned char*>(s.data()),b.data(),static_cast<int>(b.size()));if(n<0)throw Error("encode");s.resize(static_cast<std::size_t>(n));return s;}
Bytes input(std::string const& s){
 if(s.empty()||s.size()%4||s.size()>4*((cap+2)/3))throw Error("base64 size");
 auto pad=(s.ends_with("==")?2u:s.ends_with("=")?1u:0u);
 for(std::size_t i=0;i<s.size()-pad;++i)if(!((s[i]>='A'&&s[i]<='Z')||(s[i]>='a'&&s[i]<='z')||(s[i]>='0'&&s[i]<='9')||s[i]=='+'||s[i]=='/'))throw Error("base64 syntax");
 Bytes b(s.size()/4*3);int n=EVP_DecodeBlock(b.data(),reinterpret_cast<const unsigned char*>(s.data()),static_cast<int>(s.size()));
 if(n<0||static_cast<unsigned>(n)<pad||static_cast<unsigned>(n)-pad>cap)throw Error("base64 decode");
 b.resize(static_cast<std::size_t>(n)-pad);return b;
}
std::uint32_t be(const Bytes& b,std::size_t p){return (std::uint32_t(b.at(p))<<24)|(std::uint32_t(b.at(p+1))<<16)|(std::uint32_t(b.at(p+2))<<8)|b.at(p+3);}
std::uint32_t le(const Bytes& b,std::size_t p,unsigned count=4){std::uint32_t n=0;for(unsigned i=0;i<count;++i)n|=std::uint32_t(b.at(p+i))<<(i*8);return n;}
bool tag(const Bytes& b,std::size_t p,const char* s){return p<=b.size()&&b.size()-p>=4&&std::memcmp(b.data()+p,s,4)==0;}
int paeth(int a,int b,int c){int p=a+b-c,pa=std::abs(p-a),pb=std::abs(p-b),pc=std::abs(p-c);return pa<=pb&&pa<=pc?a:pb<=pc?b:c;}
Json png(const Bytes& b){
 if(b.size()<33||std::memcmp(b.data(),"\x89PNG\r\n\x1a\n",8)!=0)throw Error("PNG signature");
 std::size_t w=0,h=0,channels=0;Bytes compressed;bool header=false,ended=false,had_data=false,after_data=false;
 std::size_t chunks=0;
 for(std::size_t p=8;p<b.size();){
  if(++chunks>4096||b.size()-p<12)throw Error("PNG chunk budget");
  auto n=static_cast<std::size_t>(be(b,p));if(n>b.size()-p-12)throw Error("PNG chunk length");
  auto type=p+4,d=p+8;auto crc=crc32(0L,b.data()+type,static_cast<uInt>(n+4));if(crc!=be(b,d+n))throw Error("PNG CRC");
  if(!header&&!tag(b,type,"IHDR"))throw Error("PNG first chunk");
  if(tag(b,type,"IHDR")){
   if(header||n!=13)throw Error("PNG header");
   w=be(b,d);h=be(b,d+4);auto color=b[d+9];
   channels=color==0?1:color==2?3:color==4?2:color==6?4:0;
   if(w<1||w>2048||h<1||h>2048||!channels||b[d+8]!=8||b[d+10]||b[d+11]||b[d+12])throw Error("PNG format or dimensions");
   header=true;
  }else if(tag(b,type,"IDAT")){
   if(after_data||compressed.size()+n>cap)throw Error("PNG IDAT order/budget");
   compressed.insert(compressed.end(),b.begin()+static_cast<std::ptrdiff_t>(d),b.begin()+static_cast<std::ptrdiff_t>(d+n));had_data=true;
  }else if(tag(b,type,"IEND")){
   if(n||!had_data||d+n+4!=b.size())throw Error("PNG end");
   ended=true;break;
  }else{
   if(had_data)after_data=true;
   // Unsupported critical chunks, palette transparency and animation are rejected;
   // other ancillary metadata is ignored, never interpreted/decompressed.
   if(!(b[type]&32)||tag(b,type,"tRNS")||tag(b,type,"acTL")||tag(b,type,"fcTL")||tag(b,type,"fdAT"))throw Error("unsupported PNG chunk");
  }
  p=d+n+4;
 }
 if(!ended||compressed.empty())throw Error("PNG incomplete");
 auto stride=w*channels;Bytes filtered((stride+1)*h),pixels(stride*h);
 uLongf out=static_cast<uLongf>(filtered.size());uLong in=static_cast<uLong>(compressed.size());
 if(uncompress2(filtered.data(),&out,compressed.data(),&in)!=Z_OK||out!=filtered.size()||in!=compressed.size())throw Error("PNG deflate size");
 for(std::size_t y=0;y<h;++y){auto offset=y*(stride+1);auto filter=filtered[offset];if(filter>4)throw Error("PNG filter");
  for(std::size_t x=0;x<stride;++x){auto i=y*stride+x;int a=x>=channels?pixels[i-channels]:0,up=y?pixels[i-stride]:0,c=y&&x>=channels?pixels[i-stride-channels]:0;
   int delta=filter==1?a:filter==2?up:filter==3?(a+up)/2:filter==4?paeth(a,up,c):0;
   pixels[i]=static_cast<unsigned char>(filtered[offset+1+x]+delta);
  }
 }
 Bytes rgba(w*h*4);for(std::size_t i=0;i<w*h;++i){auto at=i*channels;auto r=pixels[at];rgba[i*4]=r;rgba[i*4+1]=channels>=3?pixels[at+1]:r;rgba[i*4+2]=channels>=3?pixels[at+2]:r;rgba[i*4+3]=channels==2||channels==4?pixels[at+channels-1]:255;}
 return Json(Json::Object{{"kind",Json("rgba8")},{"width",Json(static_cast<std::int64_t>(w))},{"height",Json(static_cast<std::int64_t>(h))},{"data",Json(base64(rgba))}});
}
Json wav(const Bytes& b){
 if(b.size()<44||!tag(b,0,"RIFF")||!tag(b,8,"WAVE")||le(b,4)!=b.size()-8)throw Error("WAV RIFF");
 unsigned rate=0,channels=0,align=0;bool fmt=false,data=false;Bytes samples;std::size_t chunks=0;
 for(std::size_t p=12;p<b.size();){
  if(++chunks>256||b.size()-p<8)throw Error("WAV chunk budget");
  auto n=static_cast<std::size_t>(le(b,p+4)),d=p+8;
  if(n>b.size()-d||n+(n&1)>b.size()-d)throw Error("WAV chunk length");
  if(tag(b,p,"fmt ")){
   if(fmt||n!=16||le(b,d,2)!=1||le(b,d+14,2)!=16)throw Error("WAV PCM16 required");
   channels=le(b,d+2,2);rate=le(b,d+4);align=le(b,d+12,2);
   if((channels!=1&&channels!=2)||rate<8000||rate>48000||align!=channels*2||le(b,d+8)!=rate*align)throw Error("WAV format");
   fmt=true;
  }else if(tag(b,p,"data")){
   if(data||!fmt||!n||n%align||n>std::size_t(rate)*align*60)throw Error("WAV sample budget");
   samples.assign(b.begin()+static_cast<std::ptrdiff_t>(d),b.begin()+static_cast<std::ptrdiff_t>(d+n));data=true;
  }
  p=d+n+(n&1);
 }
 if(!fmt||!data)throw Error("WAV incomplete");
 return Json(Json::Object{{"kind",Json("pcm16")},{"rate",Json(static_cast<std::int64_t>(rate))},{"channels",Json(static_cast<std::int64_t>(channels))},{"data",Json(base64(samples))}});
}
}
int main(){
 try{
  limits();std::string line;for(char c;std::cin.get(c)&&c!='\n';){if(line.size()> 6u*1024u*1024u)throw Error("decoder input budget");line+=c;}
  auto req=parse_json(line,{6u*1024u*1024u,16,4});fields(req,{"kind","data"});auto kind=req.at("kind").as<std::string>();auto b=input(req.at("data").as<std::string>());
  auto result=kind=="png"?png(b):kind=="wav"?wav(b):throw Error("unsupported asset format");
  std::cout<<dump_json(result)<<std::endl;return 0;
 }catch(const std::exception&){std::cout<<R"({"error":"asset rejected"})"<<std::endl;return 1;}
}
