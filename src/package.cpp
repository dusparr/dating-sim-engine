#include "dating/package.hpp"
#include <openssl/evp.h>
#include <memory>
#include <array>
#include <set>
#include <algorithm>

namespace dating {
namespace {
struct Digest {
 std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> ctx{EVP_MD_CTX_new(),EVP_MD_CTX_free};
 Digest(){if(!ctx||EVP_DigestInit_ex(ctx.get(),EVP_sha256(),nullptr)!=1)throw Error("SHA256 init");}
 void add(const char* p,std::size_t n){if(EVP_DigestUpdate(ctx.get(),p,n)!=1)throw Error("SHA256 update");}
 std::string finish(){
  unsigned char bytes[EVP_MAX_MD_SIZE];unsigned int n=0;
  if(EVP_DigestFinal_ex(ctx.get(),bytes,&n)!=1||n!=32)throw Error("SHA256 final");
  static constexpr char hex[]="0123456789abcdef";std::string out;
  for(unsigned i=0;i<n;++i){out+=hex[bytes[i]>>4];out+=hex[bytes[i]&15];}return out;
 }
};
char lower(char c){return c>='A'&&c<='Z'?char(c-'A'+'a'):c;}
std::string lowercase(std::string_view s){std::string r(s);std::transform(r.begin(),r.end(),r.begin(),lower);return r;}
bool path_char(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.';}
void exact(std::ifstream& f,char* p,std::size_t n){if(n&&!f.read(p,static_cast<std::streamsize>(n)))throw Error("truncated package");}
}
std::string sha256(std::string_view bytes){Digest h;h.add(bytes.data(),bytes.size());return h.finish();}
bool valid_digest(std::string_view s){return s.size()==64&&std::all_of(s.begin(),s.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});}
bool valid_pack_name(std::string_view s){
 if(s.empty()||s.size()>512)return false;
 auto rest=s;
 for(;;){auto slash=rest.find('/');auto part=rest.substr(0,slash);
  if(part.empty()||part=="."||part==".."||!std::all_of(part.begin(),part.end(),path_char))return false;
  if(slash==std::string_view::npos)break;
  rest.remove_prefix(slash+1);
 }
 auto dot=rest.rfind('.');
 if(dot==std::string_view::npos||dot==0)return false;
 auto suffix=lowercase(rest.substr(dot));
 static const std::set<std::string> allowed{".json",".png",".jpg",".jpeg",".webp",".ogg",".wav",".txt"};
 return allowed.contains(suffix);
}
Pack::Pack(const std::filesystem::path& path){
 if(!std::filesystem::is_regular_file(path))throw Error("not a regular package");
 file_.open(path,std::ios::binary);if(!file_)throw Error("cannot open package");
 file_.seekg(0,std::ios::end);auto end=file_.tellg();if(end<16)throw Error("package header");
 auto size=static_cast<std::uint64_t>(end);size_=size;file_.seekg(0);
 std::array<char,16> header{};exact(file_,header.data(),header.size());
 if(std::string_view(header.data(),8)!="DSPACK01")throw Error("package magic");
 std::uint64_t n=0;for(unsigned i=0;i<8;++i)n|=std::uint64_t(static_cast<unsigned char>(header[8+i]))<<(8*i);
 if(n>max_pack_index||n>size-16)throw Error("package index bounds");
 base_=16+n;if(size-base_>max_pack_data)throw Error("package data budget");
 std::string raw(static_cast<std::size_t>(n),'\0');exact(file_,raw.data(),raw.size());
 auto index=parse_json(raw);fields(index,{"kind","entries"});
 kind_=index.at("kind").as<std::string>();if(kind_!="mod"&&kind_!="profile")throw Error("package kind");
 auto& entries=index.at("entries").as<Json::Object>();if(entries.size()>max_pack_files)throw Error("package entries budget");
 std::set<std::string> names;
 for(auto& [name,row]:entries){
  if(!valid_pack_name(name)||!names.insert(lowercase(name)).second)throw Error("package name");
  auto& a=bounded_array(row,3);if(a.size()!=3)throw Error("package entry");
  auto off=static_cast<std::uint64_t>(bounded_integer(a[0],0,max_pack_data));
  auto len=static_cast<std::uint64_t>(bounded_integer(a[1],0,max_pack_data));
  auto hash=a[2].as<std::string>();
  if(off>size-base_||len>size-base_-off||!valid_digest(hash))throw Error("package entry bounds or digest");
  entries_.emplace(name,PackEntry{off,len,std::move(hash)});
 }
}
void Pack::stream(const PackEntry& e,const std::function<void(std::string_view)>& sink){
 file_.clear();file_.seekg(static_cast<std::streamoff>(base_+e.offset));if(!file_)throw Error("package seek");
 Digest h;std::array<char,65536> buf{};auto left=e.length;
 while(left){auto count=static_cast<std::size_t>(std::min<std::uint64_t>(left,buf.size()));
  exact(file_,buf.data(),count);h.add(buf.data(),count);if(sink)sink(std::string_view(buf.data(),count));left-=count;
 }
 if(h.finish()!=e.digest)throw Error("package SHA256 mismatch");
}
std::string Pack::read(std::string_view name,std::uint64_t cap){
 auto it=entries_.find(name);if(it==entries_.end())throw Error("missing package entry");
 if(cap>max_pack_data||it->second.length>cap)throw Error("entry read budget");
 std::string data;data.reserve(static_cast<std::size_t>(it->second.length));stream(it->second,[&](std::string_view chunk){data.append(chunk);});return data;
}
void Pack::stream_entry(std::string_view name,const std::function<void(std::string_view)>& sink){
 auto it=entries_.find(name);if(it==entries_.end())throw Error("missing package entry");
 stream(it->second,sink);
}
void Pack::verify(){
 std::set<PackEntry> seen;std::uint64_t total=0;
 for(auto& [name,e]:entries_)if(seen.insert(e).second){if(e.length>max_pack_data-total)throw Error("verification budget");total+=e.length;stream(e,{});}
}
std::string Pack::fingerprint(){
 file_.clear();file_.seekg(0,std::ios::end);auto end=file_.tellg();
 if(end<0||static_cast<std::uint64_t>(end)!=size_)throw Error("package size changed");
 file_.seekg(0);if(!file_)throw Error("package seek");
 Digest h;std::array<char,65536> buf{};auto left=size_;
 while(left){auto n=static_cast<std::size_t>(std::min<std::uint64_t>(left,buf.size()));exact(file_,buf.data(),n);h.add(buf.data(),n);left-=n;}
 return h.finish();
}

}
