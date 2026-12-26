#include "dating/vault.hpp"
#include "dating/detail/windows_vault_path.hpp"
#include <algorithm>

namespace dating::detail {
namespace {
wchar_t upper(wchar_t c){return c>=L'a'&&c<=L'z'?static_cast<wchar_t>(c-L'a'+L'A'):c;}
bool separator(wchar_t c){return c==L'\\'||c==L'/';}
bool component_ok(std::wstring_view s){
 if(s.empty()||s.size()>255||s==L"."||s==L".."||s.back()==L'.'||s.back()==L' ')return false;
 for(auto c:s)if(c<32||separator(c)||std::wstring_view(L"<>:\"|?*").find(c)!=std::wstring_view::npos)return false;
 auto base=s.substr(0,s.find(L'.'));
 while(!base.empty()&&base.back()==L' ')base.remove_suffix(1);
 std::wstring name(base);std::transform(name.begin(),name.end(),name.begin(),upper);
 if(name==L"CON"||name==L"PRN"||name==L"AUX"||name==L"NUL"||name==L"CONIN$"||name==L"CONOUT$")return false;
 if(name.size()==4&&(name.starts_with(L"COM")||name.starts_with(L"LPT"))&&
    ((name[3]>=L'0'&&name[3]<=L'9')||name[3]==L'\u00b9'||name[3]==L'\u00b2'||name[3]==L'\u00b3'))return false;
 return true;
}
}
WindowsVaultPath windows_vault_path(std::wstring_view input){
 // Deliberately reject UNC, device/extended paths, drive-relative paths,
 // traversal, alternate streams and ambiguous Win32 normalization.
 if(input.size()<4||input.size()>32760||upper(input[0])<L'A'||upper(input[0])>L'Z'||input[1]!=L':'||!separator(input[2]))
  throw Error("vault requires an absolute local drive folder");
 WindowsVaultPath out{std::wstring{upper(input[0]),L':',L'\\'},{}};
 std::size_t pos=3;
 while(pos<input.size()){
  auto end=input.find_first_of(L"\\/",pos);
  auto component=input.substr(pos,end==std::wstring_view::npos?input.size()-pos:end-pos);
  if(!component_ok(component)||out.components.size()>=64)throw Error("invalid Windows vault folder component");
  out.components.emplace_back(component);
  if(end==std::wstring_view::npos)break;
  pos=end+1; // A single trailing separator is permitted.
 }
 if(out.components.empty())throw Error("approve a dedicated folder, not a drive root");
 return out;
}
}

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winternl.h>
#include <openssl/rand.h>
#include <array>
#include <cstddef>
#include <cstring>
#include <memory>
#include <utility>

namespace dating {
namespace {
constexpr wchar_t filename[]=L".dating-sim-mod-data.json";
constexpr std::string_view format="dating-sim-vault-1";
// Native NT create flags, kept local to avoid WDK/SDK macro differences.
constexpr ULONG open_existing=1,create_new=2,directory_file=0x1,non_directory_file=0x40,
 sync_nonalert=0x20,open_reparse_point=0x00200000,case_insensitive=0x40;
constexpr auto status_name_not_found=0xc0000034u,status_no_such_file=0xc000000fu;

class Handle {
 HANDLE h_=INVALID_HANDLE_VALUE;
public:
 explicit Handle(HANDLE h=INVALID_HANDLE_VALUE):h_(h){}
 ~Handle(){if(valid())CloseHandle(h_);}
 Handle(const Handle&)=delete;Handle& operator=(const Handle&)=delete;
 Handle(Handle&& a)noexcept:h_(std::exchange(a.h_,INVALID_HANDLE_VALUE)){}
 Handle& operator=(Handle&& a)noexcept{
  if(this!=&a){if(valid())CloseHandle(h_);h_=std::exchange(a.h_,INVALID_HANDLE_VALUE);}return *this;
 }
 bool valid()const{return h_!=nullptr&&h_!=INVALID_HANDLE_VALUE;}
 HANDLE get()const{return h_;}
};
struct FileIdentity {
 std::uint64_t volume=0;
 std::array<unsigned char,16> id{};
 bool operator==(const FileIdentity&)const=default;
};
template<class T>
T info(HANDLE h,FILE_INFO_BY_HANDLE_CLASS c){
 T result{};
 if(!GetFileInformationByHandleEx(h,c,&result,static_cast<DWORD>(sizeof(result))))
  throw Error("cannot inspect Windows vault handle");
 return result;
}
FileIdentity identity(HANDLE h){
 const auto result=info<FILE_ID_INFO>(h,FileIdInfo);
 FileIdentity out;out.volume=static_cast<std::uint64_t>(result.VolumeSerialNumber);
 std::copy_n(result.FileId.Identifier,out.id.size(),out.id.begin());
 return out;
}
void check_directory(HANDLE h){
 if(GetFileType(h)!=FILE_TYPE_DISK)throw Error("vault directory is not a disk object");
 const auto attributes=info<FILE_ATTRIBUTE_TAG_INFO>(h,FileAttributeTagInfo);
 const auto standard=info<FILE_STANDARD_INFO>(h,FileStandardInfo);
 if(!(attributes.FileAttributes&FILE_ATTRIBUTE_DIRECTORY)||!standard.Directory||standard.DeletePending||
    (attributes.FileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DEVICE)))
  throw Error("vault rejects directory reparse points or non-directories");
}
void check_file(HANDLE h){
 if(GetFileType(h)!=FILE_TYPE_DISK)throw Error("vault data is not a disk file");
 const auto attributes=info<FILE_ATTRIBUTE_TAG_INFO>(h,FileAttributeTagInfo);
 const auto standard=info<FILE_STANDARD_INFO>(h,FileStandardInfo);
 if((attributes.FileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DEVICE))||
    standard.Directory||standard.DeletePending||standard.NumberOfLinks!=1||
    standard.EndOfFile.QuadPart<0||static_cast<std::uint64_t>(standard.EndOfFile.QuadPart)>vault_bytes)
  throw Error("vault file type/link/size");
}
Handle relative_open(HANDLE parent,std::wstring_view name,ACCESS_MASK access,ULONG share,
                     ULONG disposition,ULONG options,bool allow_missing=false){
 // Only a single, checked component is ever resolved against the pinned
 // directory. In particular no relative name may contain an NT path separator.
 if(name.empty()||name.size()>255||name==L"."||name==L".."||name.find_first_of(L"\\/:")!=std::wstring_view::npos||
    name.find(L'\0')!=std::wstring_view::npos)throw Error("invalid vault relative component");
 std::wstring terminated(name);
 UNICODE_STRING unicode{};
 unicode.Length=static_cast<USHORT>(terminated.size()*sizeof(wchar_t));
 unicode.MaximumLength=static_cast<USHORT>((terminated.size()+1)*sizeof(wchar_t));
 unicode.Buffer=terminated.data();
 OBJECT_ATTRIBUTES object{};
 object.Length=static_cast<ULONG>(sizeof(object));object.RootDirectory=parent;
 object.ObjectName=&unicode;object.Attributes=case_insensitive;
 IO_STATUS_BLOCK status_block{};
 HANDLE raw=nullptr;
 const auto status=NtCreateFile(&raw,access|SYNCHRONIZE,&object,&status_block,nullptr,
                                disposition==create_new?FILE_ATTRIBUTE_NORMAL:0,share,disposition,
                                options|sync_nonalert|open_reparse_point,nullptr,0);
 if(status<0){
  // Only genuinely absent leaf names are treated as an empty vault.
  const auto code=static_cast<std::uint32_t>(status);
  if(allow_missing&&(code==status_name_not_found||code==status_no_such_file))return Handle{};
  throw Error("Windows vault relative open failed (NTSTATUS "+std::to_string(code)+")");
 }
 Handle result(raw);if(!result.valid())throw Error("Windows vault invalid handle");return result;
}
void check_local_volume(HANDLE root,const std::wstring& drive_root){
 const auto type=GetDriveTypeW(drive_root.c_str());
 if(type!=DRIVE_FIXED&&type!=DRIVE_REMOVABLE)throw Error("vault requires a local fixed/removable drive");
 wchar_t filesystem[32]{};
 if(!GetVolumeInformationByHandleW(root,nullptr,0,nullptr,nullptr,nullptr,filesystem,static_cast<DWORD>(std::size(filesystem))))
  throw Error("cannot inspect vault volume");
 if(std::wstring_view(filesystem)!=L"NTFS"&&std::wstring_view(filesystem)!=L"ReFS")
  throw Error("Windows vault requires NTFS or ReFS");
 // Reject SUBST-style roots and any root that resolves to a folder rather than
 // a real mounted volume root. A GUID path must end immediately after its GUID.
 wchar_t final_name[128]{};
 const auto n=GetFinalPathNameByHandleW(root,final_name,static_cast<DWORD>(std::size(final_name)),VOLUME_NAME_GUID|FILE_NAME_NORMALIZED);
 if(n==0||n>=std::size(final_name))throw Error("cannot verify vault volume root");
 std::wstring_view name(final_name,n);
 if(name.ends_with(L"\\"))name.remove_suffix(1);
 if(!name.starts_with(L"\\\\?\\Volume{")||name.size()!=48||name.back()!=L'}'||
    name.find(L'}')!=name.size()-1)throw Error("vault rejects redirected drive roots");
}
class DirectoryChain {
 // Keep every ancestor handle open, without delete sharing, throughout an I/O
 // operation. Relative opens do not re-resolve an absolute path after approval.
 std::vector<Handle> handles_;
public:
 explicit DirectoryChain(const detail::WindowsVaultPath& path,bool writing){
  constexpr DWORD access=FILE_LIST_DIRECTORY|FILE_TRAVERSE|FILE_READ_ATTRIBUTES|SYNCHRONIZE;
  constexpr DWORD sharing=FILE_SHARE_READ|FILE_SHARE_WRITE;
  Handle root(CreateFileW(path.root.c_str(),access,sharing,nullptr,OPEN_EXISTING,
                         FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
  if(!root.valid())throw Error("cannot open vault drive root");
  check_directory(root.get());check_local_volume(root.get(),path.root);
  const auto root_volume=identity(root.get()).volume;
  handles_.push_back(std::move(root));
  for(std::size_t i=0;i<path.components.size();++i){
   const bool last=i+1==path.components.size();
   auto dir=relative_open(handles_.back().get(),path.components[i],access|((last&&writing)?FILE_ADD_FILE:0),
                          sharing,open_existing,directory_file);
   check_directory(dir.get());
   if(identity(dir.get()).volume!=root_volume)throw Error("vault crosses a volume boundary");
   handles_.push_back(std::move(dir));
  }
 }
 HANDLE get()const{return handles_.back().get();}
};
struct Snapshot {bool exists=false;Json::Object data;};
Snapshot read_at(HANDLE dir){
 auto file=relative_open(dir,filename,FILE_READ_DATA|FILE_READ_ATTRIBUTES,FILE_SHARE_READ,
                         open_existing,non_directory_file,true);
 if(!file.valid())return {};
 check_file(file.get());
 std::string raw;std::array<char,8192> buffer{};
 for(;;){
  DWORD got=0;
  if(!ReadFile(file.get(),buffer.data(),static_cast<DWORD>(buffer.size()),&got,nullptr))throw Error("vault read");
  if(got==0)break;
  if(got>vault_bytes-raw.size())throw Error("vault file size");
  raw.append(buffer.data(),got);
 }
 auto parsed=parse_json(raw,{vault_bytes,100000,16});fields(parsed,{"format","data"});
 if(parsed.at("format").as<std::string>()!=format)throw Error("vault format");
 return {true,validate_vault(parsed.at("data").as<Json::Object>())};
}
std::wstring temp_name(){
 unsigned char bytes[16];if(RAND_bytes(bytes,static_cast<int>(sizeof(bytes)))!=1)throw Error("vault temp randomness");
 constexpr wchar_t hex[]=L"0123456789abcdef";
 std::wstring name=L".dating-sim-vault-";
 for(auto b:bytes){name+=hex[b>>4];name+=hex[b&15];}return name;
}
class Staging {
 Handle file_;
 bool committed_=false;
public:
 explicit Staging(HANDLE dir):file_(relative_open(dir,temp_name(),FILE_WRITE_DATA|FILE_READ_ATTRIBUTES|DELETE,0,
                                                    create_new,non_directory_file)){}
 ~Staging(){
  if(!committed_&&file_.valid()){
   // Remove only the staging object we created, by its open handle.
   FILE_DISPOSITION_INFO disposition{};disposition.DeleteFile=TRUE;
   (void)SetFileInformationByHandle(file_.get(),FileDispositionInfo,&disposition,static_cast<DWORD>(sizeof(disposition)));
  }
 }
 HANDLE get()const{return file_.get();}
 void commit(HANDLE dir,bool replace){
  // Allocate aligned storage including the variable-length filename. Rename the
  // open staging handle, not an untrusted pathname. RootDirectory anchors the
  // one fixed destination name to the approved directory.
  alignas(FILE_RENAME_INFO) std::array<std::byte,sizeof(FILE_RENAME_INFO)+sizeof(filename)> storage{};
  auto* rename=std::construct_at(reinterpret_cast<FILE_RENAME_INFO*>(storage.data()));
  rename->ReplaceIfExists=replace?TRUE:FALSE;
  rename->RootDirectory=dir;
  rename->FileNameLength=static_cast<DWORD>(sizeof(filename)-sizeof(wchar_t));
  std::memcpy(storage.data()+offsetof(FILE_RENAME_INFO,FileName),filename,sizeof(filename));
  if(!SetFileInformationByHandle(get(),FileRenameInfo,rename,static_cast<DWORD>(storage.size())))
   throw Error("Windows vault atomic rename failed");
  committed_=true;
 }
};
}
bool DataVault::supported(){return true;}
DataVault::DataVault(const std::filesystem::path& folder):folder_(folder){
 const auto path=detail::windows_vault_path(folder_.wstring());
 DirectoryChain directory(path,false);const auto id=identity(directory.get());
 device_=id.volume;windows_id_=id.id;
}
Json::Object DataVault::read()const{
 DirectoryChain directory(detail::windows_vault_path(folder_.wstring()),false);
 if(identity(directory.get())!=FileIdentity{device_,windows_id_})throw Error("vault directory was replaced; reauthorize");
 return read_at(directory.get()).data;
}
void DataVault::write(const Json::Object& next,const Json::Object& expected)const{
 const auto safe=validate_vault(next),old=validate_vault(expected);
 const auto raw=dump_json_ascii(Json(Json::Object{{"format",Json(std::string(format))},{"data",Json(safe)}}));
 DirectoryChain directory(detail::windows_vault_path(folder_.wstring()),true);
 if(identity(directory.get())!=FileIdentity{device_,windows_id_})throw Error("vault directory was replaced; reauthorize");
 const auto before=read_at(directory.get());if(before.data!=old)throw Error("vault changed on disk");
 Staging stage(directory.get());check_file(stage.get());
 std::size_t written=0;
 while(written<raw.size()){
  DWORD count=0;
  if(!WriteFile(stage.get(),raw.data()+written,static_cast<DWORD>(raw.size()-written),&count,nullptr)||count==0)
   throw Error("vault write");
  written+=count;
 }
 if(!FlushFileBuffers(stage.get()))throw Error("vault flush");
 check_file(stage.get());
 // Stale-snapshot checks, not a cross-process compare-and-swap protocol.
 const auto again=read_at(directory.get());
 if(again.exists!=before.exists||again.data!=old)throw Error("vault changed before commit");
 stage.commit(directory.get(),before.exists);
}
}
#endif
