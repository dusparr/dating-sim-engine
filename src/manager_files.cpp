#include "dating/detail/manager_files.hpp"
#include "dating/detail/windows_vault_path.hpp"
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <algorithm>
#include <array>
#include <memory>
#include <set>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__unix__) || defined(__APPLE__)
#include <fcntl.h>
#include <unistd.h>
#else
#error Native manager requires Windows or POSIX filesystem support
#endif

namespace dating::detail {
namespace {
class Hash {
 std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> ctx_{EVP_MD_CTX_new(),EVP_MD_CTX_free};
public:
 Hash(){if(!ctx_||EVP_DigestInit_ex(ctx_.get(),EVP_sha256(),nullptr)!=1)throw Error("SHA256 init");}
 void add(std::string_view v){if(EVP_DigestUpdate(ctx_.get(),v.data(),v.size())!=1)throw Error("SHA256 update");}
 std::string finish(){
  unsigned char bytes[EVP_MAX_MD_SIZE];unsigned n=0;
  if(EVP_DigestFinal_ex(ctx_.get(),bytes,&n)!=1||n!=32)throw Error("SHA256 final");
  constexpr char hex[]="0123456789abcdef";std::string out;
  for(unsigned i=0;i<n;++i){out+=hex[bytes[i]>>4];out+=hex[bytes[i]&15];}return out;
 }
};
fs::file_status checked_status(const fs::path& path){
 std::error_code ec;auto s=fs::symlink_status(path,ec);
 if(ec&&ec!=std::errc::no_such_file_or_directory)throw Error("cannot check manager path");
 if(s.type()==fs::file_type::not_found)return s;
 if(ec||fs::is_symlink(s))throw Error("manager rejects symbolic links");
#ifdef _WIN32
 auto attributes=GetFileAttributesW(path.c_str());
 if(attributes==INVALID_FILE_ATTRIBUTES||(attributes&FILE_ATTRIBUTE_REPARSE_POINT)||(attributes&FILE_ATTRIBUTE_DEVICE))
  throw Error("manager rejects redirected Windows paths");
#endif
 return s;
}
std::string ascii_name(const fs::path& path){
 auto bytes=path.generic_u8string();return {bytes.begin(),bytes.end()};
}
void walk_parents(const fs::path& path,bool create){
 auto here=path.root_path();
 if(here.empty()||!fs::is_directory(checked_status(here)))throw Error("manager requires absolute directory");
 for(auto& component:path.relative_path()){
  if(component.empty()||component=="."||component=="..")throw Error("invalid manager path component");
  here/=component;
  auto s=checked_status(here);
  if(s.type()==fs::file_type::not_found&&create){fs::create_directory(here);s=checked_status(here);}
  if(!fs::is_directory(s))throw Error("manager directory missing or invalid");
 }
}
std::string lower(std::string s){for(auto& c:s)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');return s;}
struct Blob {
 std::uint64_t size;
 std::string digest;
 std::function<void(const Sink&)> read;
};
using Blobs=std::map<std::string,Blob,std::less<>>;
std::uint64_t scan(const fs::path& path,std::uint64_t cap,const Sink& sink){
 require_regular(path);
 std::ifstream file(path,std::ios::binary);if(!file)throw Error("cannot open manager input");
 std::array<char,65536> buffer{};std::uint64_t total=0;
 while(file){
  file.read(buffer.data(),static_cast<std::streamsize>(buffer.size()));auto n=static_cast<std::uint64_t>(file.gcount());
  if(n>cap-total)throw Error("manager file byte budget");
  total+=n;if(n&&sink)sink(std::string_view(buffer.data(),static_cast<std::size_t>(n)));
 }
 if(!file.eof()||file.bad())throw Error("manager file read");
 return total;
}
void output(std::ostream& file,std::string_view bytes){
 file.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));if(!file)throw Error("manager file write");
}
void write_pack(const Blobs& blobs,const fs::path& target,std::string_view kind){
 if(blobs.size()>max_pack_files)throw Error("pack entries budget");
 Json::Object entries;std::map<std::string,std::pair<std::uint64_t,std::uint64_t>,std::less<>> unique;
 std::vector<const Blob*> payloads;std::set<std::string> names;std::uint64_t total=0;
 for(auto& [name,blob]:blobs){
  if(!valid_pack_name(name)||!names.insert(lower(name)).second||!valid_digest(blob.digest)||blob.size>max_pack_data)
   throw Error("invalid pack blob");
  auto [it,added]=unique.emplace(blob.digest,std::pair{total,blob.size});
  if(added){if(blob.size>max_pack_data-total)throw Error("pack byte budget");total+=blob.size;payloads.push_back(&blob);}
  else if(it->second.second!=blob.size)throw Error("pack digest length collision");
  entries.emplace(name,Json(Json::Array{Json(static_cast<std::int64_t>(it->second.first)),Json(static_cast<std::int64_t>(blob.size)),Json(blob.digest)}));
 }
 auto index=dump_json_ascii(Json(Json::Object{{"entries",Json(std::move(entries))},{"kind",Json(std::string(kind))}}));
 if(index.size()>max_pack_index)throw Error("pack index budget");
 if(regular_exists(target))throw Error("staging output already exists");
 std::ofstream file(target,std::ios::binary|std::ios::trunc);if(!file)throw Error("cannot create staged pack");
 output(file,"DSPACK01");
 std::array<char,8> length{};auto n=static_cast<std::uint64_t>(index.size());
 for(unsigned i=0;i<8;++i)length[i]=static_cast<char>((n>>(8*i))&255u);
 output(file,std::string_view(length.data(),length.size()));output(file,index);
 for(auto* blob:payloads){
  std::uint64_t bytes=0;Hash hash;
  blob->read([&](std::string_view chunk){
   if(chunk.size()>blob->size-bytes)throw Error("pack source changed");
   bytes+=chunk.size();hash.add(chunk);output(file,chunk);
  });
  if(bytes!=blob->size||hash.finish()!=blob->digest)throw Error("pack source changed");
 }
 file.flush();if(!file)throw Error("pack flush");file.close();if(!file)throw Error("pack close");
 flush_file(target);
}
std::string token(){
 unsigned char bytes[16];if(RAND_bytes(bytes,sizeof(bytes))!=1)throw Error("stage randomness");
 constexpr char hex[]="0123456789abcdef";std::string out;
 for(auto b:bytes){out+=hex[b>>4];out+=hex[b&15];}return out;
}
}
fs::path absolute_checked(const fs::path& path){
 if(path.empty())throw Error("empty manager path");
 for(auto& part:path.relative_path())if(part=="."||part=="..")throw Error("manager path traversal");
#ifdef _WIN32
 if(path.has_root_name()!=path.has_root_directory())throw Error("manager rejects drive-relative paths");
#endif
 auto full=fs::absolute(path).make_preferred();
 // Refuse traversal instead of canonicalizing through symlinks.
 for(auto& part:full.relative_path())if(part=="."||part=="..")throw Error("manager path traversal");
#ifdef _WIN32
 // Local drive paths only. No UNC, device namespace, ADS or drive-relative forms.
 auto name=full.wstring();
 if(name.size()<3||name[1]!=L':'||name[2]!=L'\\'||
    !((name[0]>=L'A'&&name[0]<=L'Z')||(name[0]>=L'a'&&name[0]<=L'z')))throw Error("manager requires local drive path");
 if(name.find(L':',2)!=std::wstring::npos)throw Error("manager rejects alternate streams");
 for(auto& component:full.relative_path()){
  auto text=component.wstring();if(text.empty()||text.back()==L'.'||text.back()==L' '||
   text.find_first_of(L"<>\"|?*")!=std::wstring::npos)throw Error("ambiguous Windows path");
 }
 if(full!=full.root_path())(void)windows_vault_path(name);
 auto type=GetDriveTypeW(full.root_path().c_str());
 if(type!=DRIVE_FIXED&&type!=DRIVE_REMOVABLE)throw Error("manager requires local drive");
#endif
 return full;
}
void require_directory(const fs::path& path){walk_parents(absolute_checked(path),false);}
void ensure_directory(const fs::path& path){walk_parents(absolute_checked(path),true);}
bool regular_exists(const fs::path& path){
 auto full=absolute_checked(path);require_directory(full.parent_path());auto s=checked_status(full);
 if(s.type()==fs::file_type::not_found)return false;
 if(!fs::is_regular_file(s)||fs::hard_link_count(full)!=1)throw Error("manager rejects linked or non-regular files");
 return true;
}
void require_regular(const fs::path& path){if(!regular_exists(path))throw Error("manager file missing");}
std::string fingerprint_file(const fs::path& path,std::uint64_t cap){Hash hash;scan(path,cap,[&](auto chunk){hash.add(chunk);});return hash.finish();}
void flush_file(const fs::path& path){
 require_regular(path);
#ifdef _WIN32
 auto handle=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
 if(handle==INVALID_HANDLE_VALUE)throw Error("cannot open staged file for flush");
 bool ok=FlushFileBuffers(handle)!=0;CloseHandle(handle);if(!ok)throw Error("manager flush");
#else
 int fd=::open(path.c_str(),O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
 if(fd<0)throw Error("cannot open staged file for flush");
 bool ok=::fsync(fd)==0;::close(fd);if(!ok)throw Error("manager flush");
#endif
}
std::string read_file_bounded(const fs::path& path,std::uint64_t cap){
 std::string result;scan(path,cap,[&](auto bytes){result.append(bytes);});return result;
}
void write_staged_file(const fs::path& target,std::string_view bytes,std::uint64_t cap){
 if(bytes.size()>cap||regular_exists(target))throw Error("staged file size or identity");
 std::ofstream file(target,std::ios::binary|std::ios::trunc);if(!file)throw Error("cannot create staged file");
 output(file,bytes);file.flush();if(!file)throw Error("stage flush");file.close();if(!file)throw Error("stage close");
 flush_file(target);
}
void copy_file_bounded(const fs::path& source,const fs::path& target){
 if(regular_exists(target))throw Error("staging output already exists");
 std::ofstream file(target,std::ios::binary|std::ios::trunc);if(!file)throw Error("cannot create staged input");
 scan(source,max_pack_bytes,[&](auto bytes){output(file,bytes);});
 file.flush();if(!file)throw Error("stage flush");file.close();if(!file)throw Error("stage close");flush_file(target);
}
Stage::Stage(const fs::path& root){
 require_directory(root);
 for(int i=0;i<8;++i){auto candidate=root/(".stage-"+token());if(fs::create_directory(candidate)){path_=std::move(candidate);return;}}
 throw Error("cannot create manager staging directory");
}
Stage::~Stage(){
 if(!path_.empty()){
  // Only known filenames are removed. A private staging directory is required.
  std::error_code ec;fs::remove(path_/"input.dsmod",ec);fs::remove(path_/"profile.dspack",ec);fs::remove(path_/"save.json",ec);fs::remove(path_,ec);
 }
}
void publish_blob(const fs::path& staged,const fs::path& target,std::string_view digest){
 if(!valid_digest(digest)||fingerprint_file(staged)!=digest)throw Error("staged blob identity");
 if(regular_exists(target)){
  if(fingerprint_file(target)!=digest)throw Error("existing cache blob corrupt");
  return;
 }
 // Writers sharing one manager root are serialized by the SQLite transaction.
 // No replacement of existing content is intended; same-user filesystem races
 // outside that protocol are outside the private-root trust assumption.
 fs::rename(staged,target);
#ifndef _WIN32
 int fd=::open(target.parent_path().c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
 if(fd>=0){(void)::fsync(fd);::close(fd);}
#endif
}
void build_mod_entries(const std::map<std::string,std::string,std::less<>>& entries,const fs::path& target){
 Blobs blobs;std::uint64_t total=0;
 for(auto& [name,bytes]:entries){if(bytes.size()>max_pack_data-total)throw Error("source byte budget");total+=bytes.size();blobs.emplace(name,Blob{bytes.size(),sha256(bytes),[&bytes](const Sink& sink){sink(bytes);}});}
 write_pack(blobs,target,"mod");
}
void build_mod(const fs::path& source,const fs::path& target){
 auto root=absolute_checked(source);require_directory(root);
 Blobs blobs;std::size_t visited=0;std::uint64_t total=0;
 for(fs::recursive_directory_iterator it(root),end;it!=end;++it){
  auto path=it->path();auto s=checked_status(path);if(++visited>max_pack_files+4096||it.depth()>32)throw Error("source tree budget");
  if(fs::is_directory(s))continue;
  if(!fs::is_regular_file(s)||fs::hard_link_count(path)!=1)throw Error("source file type");
  auto name=ascii_name(path.lexically_relative(root));
  if(!valid_pack_name(name)||blobs.size()>=max_pack_files)throw Error("source file name or count");
  Hash hash;auto size=scan(path,max_pack_data-total,[&](auto bytes){hash.add(bytes);});total+=size;
  blobs.emplace(name,Blob{size,hash.finish(),[path,size](const Sink& sink){if(scan(path,size,sink)!=size)throw Error("source file changed");}});
 }
 if(!blobs.contains("manifest.json")||blobs.at("manifest.json").size>1024u*1024u)throw Error("missing or oversized manifest");
 // Validate manifest again from the staged package before accepting the result.
 write_pack(blobs,target,"mod");
}
void build_profile(const fs::path& cache,const Json& lock,const fs::path& target){
 fields(lock,{"schema_version","packages"});bounded_integer(lock.at("schema_version"),1,1);
 std::vector<std::unique_ptr<Pack>> packs;Blobs blobs;std::set<std::string> ids;std::uint64_t total=0;
 for(auto& row:bounded_array(lock.at("packages"),128)){
  fields(row,{"id","version","sha256"});auto id=row.at("id").as<std::string>(),ver=row.at("version").as<std::string>(),digest=row.at("sha256").as<std::string>();
  if(!valid_mod_id(id)||!valid_digest(digest)||!ids.insert(id).second)throw Error("compile identity");
  auto path=cache/(digest+".dsmod");require_regular(path);
  auto pack=std::make_unique<Pack>(path);if(pack->kind()!="mod"||pack->fingerprint()!=digest)throw Error("compile source digest");
  pack->verify();auto m=parse_manifest(parse_json(pack->read("manifest.json",1024u*1024u)));
  if(m.id!=id||m.version!=ver)throw Error("compile source identity");
  auto* ptr=pack.get();packs.push_back(std::move(pack));
  for(auto& [name,entry]:ptr->entries()){
   if(entry.length>max_pack_data-total||blobs.size()>=max_pack_files-1)throw Error("compile budget");
   total+=entry.length;
   blobs.emplace("mods/"+id+"/"+name,Blob{entry.length,entry.digest,[ptr,name](const Sink& sink){ptr->stream_entry(name,sink);}});
  }
 }
 auto profile=dump_json_ascii(Json(Json::Object{{"compiler",Json("container-v1")},{"lock",lock}}));
 if(profile.size()>1024u*1024u)throw Error("profile metadata budget");
 blobs.emplace("profile.json",Blob{profile.size(),sha256(profile),[&](const Sink& sink){sink(profile);}});
 write_pack(blobs,target,"profile");
}
}
