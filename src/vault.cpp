#include "dating/vault.hpp"
#include <array>
#if defined(__unix__) || defined(__APPLE__)
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
#include <openssl/rand.h>
#endif

namespace dating {
namespace {
constexpr std::string_view format="dating-sim-vault-1";
constexpr const char* filename=".dating-sim-mod-data.json";
std::string encode(const Json::Object& data){
 return dump_json_ascii(Json(Json::Object{{"format",Json(std::string(format))},{"data",Json(data)}}));
}

}
Json vault_value(const Json& j){
 auto clean=script::Value::from_json(j).to_json();
 if(dump_json_ascii(clean).size()>vault_value_bytes)throw Error("vault value byte budget");
 return clean;
}
Json::Object validate_vault(const Json::Object& data){
 if(data.size()>vault_keys)throw Error("vault key budget");
 Json::Object clean;for(auto& [k,v]:data){require_id(k);clean.emplace(k,vault_value(v));}
 if(encode(clean).size()>vault_bytes)throw Error("vault byte budget");
 return clean;
}
#if defined(__unix__) || defined(__APPLE__)
namespace {
class Fd {
 int fd_=-1;
public:
 explicit Fd(int fd):fd_(fd){}
 ~Fd(){if(fd_>=0)::close(fd_);}
 Fd(const Fd&)=delete;Fd& operator=(const Fd&)=delete;
 int get()const{return fd_;}
};
int directory(const std::filesystem::path& path,std::uint64_t device,std::uint64_t inode,bool verify){
 int fd=::open(path.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
 if(fd<0)throw Error("cannot open approved vault directory");
 struct stat s{};
 if(::fstat(fd,&s)!=0||!S_ISDIR(s.st_mode)||(verify&&(static_cast<std::uint64_t>(s.st_dev)!=device||static_cast<std::uint64_t>(s.st_ino)!=inode))){
  ::close(fd);throw Error("vault directory was replaced; reauthorize");
 }
 return fd;
}
Json::Object read_at(int dir){
 int f=::openat(dir,filename,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
 if(f<0){if(errno==ENOENT)return {};throw Error("cannot open vault data");}
 Fd fd(f);struct stat s{};
 if(::fstat(f,&s)!=0||!S_ISREG(s.st_mode)||s.st_nlink!=1||s.st_size<0||static_cast<std::uint64_t>(s.st_size)>vault_bytes)throw Error("vault file type/link/size");
 std::string raw;std::array<char,8192> buf{};
 while(true){
  auto n=::read(f,buf.data(),buf.size());if(n<0){if(errno==EINTR)continue;throw Error("vault read");}
  if(!n)break;
  if(static_cast<std::size_t>(n)>vault_bytes-raw.size())throw Error("vault file size");
  raw.append(buf.data(),static_cast<std::size_t>(n));
 }
 auto parsed=parse_json(raw,{vault_bytes,100000,16});fields(parsed,{"format","data"});
 if(parsed.at("format").as<std::string>()!=format)throw Error("vault format");
 return validate_vault(parsed.at("data").as<Json::Object>());
}
std::string temp_name(){
 unsigned char bytes[16];if(RAND_bytes(bytes,sizeof(bytes))!=1)throw Error("vault temp randomness");
 static constexpr char hex[]="0123456789abcdef";std::string name=".dating-sim-vault-";
 for(auto b:bytes){name+=hex[b>>4];name+=hex[b&15];}return name;
}
}
bool DataVault::supported(){return true;}
DataVault::DataVault(const std::filesystem::path& folder):folder_(std::filesystem::canonical(folder)){
 Fd fd(directory(folder_,0,0,false));struct stat s{};
 if(::fstat(fd.get(),&s)!=0)throw Error("vault directory identity");
 device_=static_cast<std::uint64_t>(s.st_dev);inode_=static_cast<std::uint64_t>(s.st_ino);
}
Json::Object DataVault::read()const{Fd dir(directory(folder_,device_,inode_,true));return read_at(dir.get());}
void DataVault::write(const Json::Object& next,const Json::Object& expected)const{
 auto safe=validate_vault(next);auto old=validate_vault(expected);auto raw=encode(safe);
 Fd dir(directory(folder_,device_,inode_,true));
 if(read_at(dir.get())!=old)throw Error("vault changed on disk");
 auto name=temp_name();
 int f=::openat(dir.get(),name.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
 if(f<0)throw Error("vault staging file");
 struct Cleanup {int dir;std::string name;~Cleanup(){if(!name.empty())::unlinkat(dir,name.c_str(),0);}} cleanup{dir.get(),name};
 {
  Fd fd(f);std::size_t written=0;
  while(written<raw.size()){
   auto n=::write(fd.get(),raw.data()+written,raw.size()-written);
   if(n<0&&errno==EINTR)continue;
   if(n<=0)throw Error("vault write");
   written+=static_cast<std::size_t>(n);
  }
  if(::fsync(fd.get())!=0)throw Error("vault flush");
 }
 // Recheck before rename. This is stale-snapshot detection, not a cross-process lock.
 if(read_at(dir.get())!=old)throw Error("vault changed before commit");
 if(::renameat(dir.get(),name.c_str(),dir.get(),filename)!=0)throw Error("vault rename");
 cleanup.name.clear();
 // File contents were flushed before atomic rename; directory durability is best effort.
 (void)::fsync(dir.get());
}
#elif !defined(_WIN32)
bool DataVault::supported(){return false;}
DataVault::DataVault(const std::filesystem::path&){throw Error("native file vault not supported on this platform");}
Json::Object DataVault::read()const{throw Error("native file vault not supported on this platform");}
void DataVault::write(const Json::Object&,const Json::Object&)const{throw Error("native file vault not supported on this platform");}
#endif
}
