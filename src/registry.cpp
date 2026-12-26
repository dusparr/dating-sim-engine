#include "dating/registry.hpp"
#include "dating/package.hpp"
#include "discovery.hpp"
#include <curl/curl.h>
#include <openssl/evp.h>
#include <algorithm>
#include <array>
#include <deque>
#include <memory>
#include <set>

namespace dating {
namespace {
constexpr std::size_t metadata_limit=2u*1024u*1024u,source_limit=64u*1024u*1024u,package_limit=128u*1024u*1024u;
std::string str(const Json& j){return j.as<std::string>();}
bool alnum(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9');}
bool hex40(std::string_view s){return s.size()==40&&std::all_of(s.begin(),s.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});}
bool decimal(std::string_view s){return !s.empty()&&s.size()<=20&&std::all_of(s.begin(),s.end(),[](char c){return c>='0'&&c<='9';})&&s!="0";}
bool path_ok(std::string_view s,std::size_t max=240){
 if(s.empty()||s.size()>max)return false;
 for(;;){auto slash=s.find('/');auto part=s.substr(0,slash);
  if(part.empty()||part=="."||part==".."||!std::all_of(part.begin(),part.end(),[](char c){return alnum(c)||c=='_'||c=='-'||c=='.';}))return false;
  if(slash==s.npos)return true;
  s.remove_prefix(slash+1);
 }
}
bool repo_ok(std::string_view s){return path_ok(s,200)&&std::count(s.begin(),s.end(),'/')==1;}
std::string lower(std::string s){for(auto& c:s)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');return s;}
std::string encode(std::string_view s){if(s.empty()||s.size()>240)throw Error("branch name budget");constexpr char h[]="0123456789ABCDEF";std::string out;
 for(unsigned char c:s){if(alnum(static_cast<char>(c))||c=='-'||c=='_'||c=='.'||c=='~')out+=static_cast<char>(c);else{out+='%';out+=h[c>>4];out+=h[c&15];}}return out;
}
std::string raw_url(std::string_view repo,std::string_view sha,std::string_view path){
 if(!repo_ok(repo)||!hex40(sha)||!path_ok(path,512))throw Error("invalid pinned GitHub path");
 return "https://raw.githubusercontent.com/"+std::string(repo)+"/"+std::string(sha)+"/"+std::string(path);
}
std::string api(std::string_view repo){if(!repo_ok(repo))throw Error("invalid GitHub repository");return "https://api.github.com/repos/"+std::string(repo);}
Json parse_metadata(const std::string& raw){return parse_json(raw,{metadata_limit,250000,48});}
struct Buffer {std::string data;std::size_t limit;};
size_t write_cb(char* p,size_t size,size_t nmemb,void* context)noexcept{
 auto* b=static_cast<Buffer*>(context);if(size&&nmemb>SIZE_MAX/size)return 0;auto n=size*nmemb;
 if(n>b->limit-b->data.size())return 0;
 try{b->data.append(p,n);return n;}catch(...){return 0;}
}
std::string git_blob_hash(std::string_view bytes){
 auto header="blob "+std::to_string(bytes.size());header.push_back('\0');
 std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(),EVP_MD_CTX_free);
 unsigned char result[EVP_MAX_MD_SIZE];unsigned n=0;
 if(!ctx||EVP_DigestInit_ex(ctx.get(),EVP_sha1(),nullptr)!=1||EVP_DigestUpdate(ctx.get(),header.data(),header.size())!=1||
    EVP_DigestUpdate(ctx.get(),bytes.data(),bytes.size())!=1||EVP_DigestFinal_ex(ctx.get(),result,&n)!=1||n!=20)throw Error("Git blob hash");
 std::string out;constexpr char h[]="0123456789abcdef";for(unsigned i=0;i<n;++i){out+=h[result[i]>>4];out+=h[result[i]&15];}return out;
}
struct Pinned {std::string id,name,sha,tree;};
}
std::string github_fetch(const std::string& url,std::size_t cap){
 // No user-controlled schemes, hosts, credentials, proxies or redirects.
 if((!url.starts_with("https://api.github.com/repos/")&&!url.starts_with("https://raw.githubusercontent.com/"))||
    url.find_first_of("\r\n\t #\\")!=url.npos||cap>package_limit||cap==0)throw Error("GitHub request policy");
 static const auto initialized=curl_global_init(CURL_GLOBAL_DEFAULT);
 if(initialized!=CURLE_OK)throw Error("HTTP initialization");
 std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> curl(curl_easy_init(),curl_easy_cleanup);
 if(!curl)throw Error("HTTP initialization");
 Buffer b{{},cap};auto* h=curl.get();
 auto set=[&](auto opt,auto v){if(curl_easy_setopt(h,opt,v)!=CURLE_OK)throw Error("HTTP option");};
 set(CURLOPT_URL,url.c_str());set(CURLOPT_FOLLOWLOCATION,0L);set(CURLOPT_PROXY,"");set(CURLOPT_CONNECTTIMEOUT,15L);set(CURLOPT_TIMEOUT,90L);
 set(CURLOPT_SSL_VERIFYPEER,1L);set(CURLOPT_SSL_VERIFYHOST,2L);set(CURLOPT_USERAGENT,"DatingSimEngine/0.1");set(CURLOPT_NOSIGNAL,1L);
#if LIBCURL_VERSION_NUM >= 0x075500
 set(CURLOPT_PROTOCOLS_STR,"https");
#else
 set(CURLOPT_PROTOCOLS,static_cast<long>(CURLPROTO_HTTPS));
#endif
 set(CURLOPT_WRITEFUNCTION,&write_cb);set(CURLOPT_WRITEDATA,&b);
 auto rc=curl_easy_perform(h);if(rc!=CURLE_OK)throw Error("GitHub transfer failed or exceeded budget: "+std::string(curl_easy_strerror(rc)));
 long code=0;if(curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&code)!=CURLE_OK||code!=200)throw Error("GitHub HTTP status "+std::to_string(code));
 return std::move(b.data);
}
Json RemoteMod::document()const{return Json(Json::Object{{"repository_id",Json(repository_id)},{"repository",Json(repository)},{"commit",Json(commit)},{"tree",Json(tree)},{"path",Json(path)},{"package",Json(package)},{"sha256",Json(digest)},{"manifest",manifest.source}});}
RemoteMod parse_remote(const Json& j){
 fields(j,{"repository_id","repository","commit","tree","path","package","sha256","manifest"});
 RemoteMod m{str(j.at("repository_id")),str(j.at("repository")),str(j.at("commit")),str(j.at("tree")),str(j.at("path")),str(j.at("package")),str(j.at("sha256")),parse_manifest(j.at("manifest"))};
 if(!decimal(m.repository_id)||!repo_ok(m.repository)||!hex40(m.commit)||!hex40(m.tree)||!path_ok(m.path)||!m.path.ends_with("manifest.json")||
    (m.path!="manifest.json"&&!m.path.ends_with("/manifest.json"))||
    (!m.package.empty()&&(!path_ok(m.package)||!m.package.ends_with(".dsmod")||!valid_digest(m.digest)))||
    (m.package.empty()&&!m.digest.empty()))throw Error("registry source identity");
 return m;
}
RegistrySnapshot discover_github(std::string_view repo,const RegistryFetch& fetch,std::size_t limit){
 if(!repo_ok(repo)||!limit||limit>512)throw Error("registry root or request budget");
 RegistrySnapshot result;std::map<std::string,Pinned,std::less<>> names,identities;std::map<CatalogKey,Pinned> pinned;
 std::map<CatalogKey,RemoteMod> mods;std::size_t bytes=0,total_metadata=0,refs=0;
 auto request=[&](const std::string& url){if(++result.requests>limit)throw Error("registry request budget");auto raw=fetch(url,metadata_limit);if(raw.size()>metadata_limit||raw.size()>32u*1024u*1024u-total_metadata)throw Error("registry response budget");total_metadata+=raw.size();return parse_metadata(raw);};
 auto pin=[&](const std::string& name){
  if(!repo_ok(name))throw Error("catalog repository");
  auto alias=lower(name);if(auto it=names.find(alias);it!=names.end())return it->second;
  auto meta=request(api(name));auto canonical=str(meta.at("full_name"));if(!repo_ok(canonical))throw Error("canonical repository");
  auto id=std::to_string(bounded_integer(meta.at("id"),1,INT64_MAX));if(auto it=identities.find(id);it!=identities.end()){names.emplace(alias,it->second);names.emplace(lower(canonical),it->second);return it->second;}
  auto commit=request(api(canonical)+"/commits/"+encode(str(meta.at("default_branch"))));auto sha=str(commit.at("sha"));auto tree=str(commit.at("commit").at("tree").at("sha"));if(!hex40(sha)||!hex40(tree))throw Error("invalid commit identity");
  Pinned p{id,canonical,sha,tree};identities.emplace(id,p);names.emplace(alias,p);names.emplace(lower(canonical),p);return p;
 };
 auto key_for=[&](const std::string& name,const std::string& path){if(!path_ok(path))throw Error("catalog path");auto p=pin(name);CatalogKey key{p.id,p.sha,path};pinned.emplace(key,p);return key;};
 auto root=key_for(std::string(repo),"catalog.json");
 auto graph=discover({root},[&](const CatalogKey& k){
  auto p=pinned.at(k);auto c=request(raw_url(p.name,p.sha,k.path));fields(c,{"schema_version","name","sources","mods"});bounded_integer(c.at("schema_version"),1,1);if(str(c.at("name")).size()>200)throw Error("catalog name");
  std::vector<CatalogKey> children;
  for(auto& row:bounded_array(c.at("sources"),256)){fields(row,{"type","repository","path"});if(str(row.at("type"))!="catalog"||++refs>4096)throw Error("catalog reference budget");children.push_back(key_for(str(row.at("repository")),str(row.at("path"))));}
  for(auto& row:bounded_array(c.at("mods"),512)){
   fields(row,{"id","repository","manifest"},{"package","sha256"});if(++refs>4096)throw Error("registry reference budget");
   auto mp=str(row.at("manifest"));auto mk=key_for(str(row.at("repository")),mp);auto source=pinned.at(mk);
   std::string package=row.get("package")?str(row.at("package")):"",digest=row.get("sha256")?str(row.at("sha256")):"";
   if(!mods.contains(mk)){
    if(mods.size()>=512)throw Error("registry mod budget");
    auto manifest=request(raw_url(source.name,source.sha,mp));auto m=parse_manifest(manifest);
    auto entry=parse_remote(RemoteMod{source.id,source.name,source.sha,source.tree,mp,package,digest,m}.document());auto length=dump_json_ascii(entry.document()).size();if(length>16u*1024u*1024u-bytes)throw Error("registry catalog byte budget");bytes+=length;mods.emplace(mk,std::move(entry));
   }
   const auto& m=mods.at(mk);if(m.manifest.id!=str(row.at("id"))||m.package!=package||m.digest!=digest)throw Error("conflicting registry advertisement");
  }
  return children;
 });
 if(graph.truncated)throw Error("registry traversal budget");
 result.catalogs=graph.visited.size();result.edges=graph.edges.size();
 for(auto& [key,m]:mods)result.mods.push_back(std::move(m));
 return result;
}
SourceEntries fetch_source(const RemoteMod& untrusted,const RegistryFetch& fetch){
 auto m=parse_remote(untrusted.document());if(!m.package.empty())throw Error("expected source directory");
 auto prefix=m.path.substr(0,m.path.size()-std::string("manifest.json").size());
 auto tree=parse_metadata(fetch(api(m.repository)+"/git/trees/"+m.tree+"?recursive=1",metadata_limit));
 if(tree.at("truncated").as<bool>()||str(tree.at("sha"))!=m.tree)throw Error("incomplete GitHub tree");
 struct Entry{std::string full,hash;std::size_t size;};std::map<std::string,Entry,std::less<>> files;std::set<std::string> folded;std::size_t total=0;
 for(auto& row:bounded_array(tree.at("tree"),20000)){
  auto full=str(row.at("path"));if(!full.starts_with(prefix)||full==prefix)continue;
  auto type=str(row.at("type")),mode=str(row.at("mode"));if(type=="tree"&&mode=="040000")continue;
  auto name=full.substr(prefix.size());
  // Never download gitlinks, symlinks, executable files or unsupported names.
  if(type!="blob"||mode!="100644"||!path_ok(full,512)||!valid_pack_name(name)||!folded.insert(lower(name)).second||files.size()>=512)throw Error("unsupported source tree entry");
  auto length=static_cast<std::size_t>(bounded_integer(row.at("size"),0,16u*1024u*1024u));auto hash=str(row.at("sha"));
  if(!hex40(hash)||length>source_limit-total)throw Error("source download budget");
  total+=length;files.emplace(name,Entry{full,hash,length});
 }
 if(!files.contains("manifest.json"))throw Error("missing source manifest");
 SourceEntries entries;for(auto& [name,file]:files){auto raw=fetch(raw_url(m.repository,m.commit,file.full),std::max<std::size_t>(file.size,1));
  if(raw.size()!=file.size||git_blob_hash(raw)!=file.hash)throw Error("GitHub source blob mismatch");
  entries.emplace(name,std::move(raw));
 }
 if(parse_manifest(parse_json(entries.at("manifest.json"))).source!=m.manifest.source)throw Error("download manifest mismatch");
 return entries;
}
std::string fetch_package(const RemoteMod& untrusted,const RegistryFetch& fetch){
 auto m=parse_remote(untrusted.document());if(m.package.empty())throw Error("package not advertised");
 auto bytes=fetch(raw_url(m.repository,m.commit,m.package),package_limit);
 if(bytes.size()>package_limit||sha256(bytes)!=m.digest)throw Error("download SHA256 mismatch");
 return bytes;
}
Json provider_link(const Json& request){
 auto p=str(request.at("provider"));std::string url;
 if(p=="nexus"){
  fields(request,{"provider","game","mod_id"});auto game=str(request.at("game")),id=str(request.at("mod_id"));
  if(game.empty()||game.size()>80||!std::all_of(game.begin(),game.end(),[](char c){return alnum(c)||c=='-';})||!decimal(id))throw Error("invalid Nexus identity");
  url="https://www.nexusmods.com/"+game+"/mods/"+id+"?tab=files";
 }else if(p=="loverslab"){
  fields(request,{"provider","file"});auto file=str(request.at("file"));
  if(file.empty()||file.size()>160||!std::all_of(file.begin(),file.end(),[](char c){return alnum(c)||c=='-'||c=='_';})||!decimal(file.substr(0,file.find('-'))))throw Error("invalid LoversLab file identity");
  url="https://www.loverslab.com/files/file/"+file+"/";
 }else throw Error("unsupported provider");
 return Json(Json::Object{{"provider",Json(p)},{"url",Json(url)},{"mode",Json("browser-authorized-import")}});
}
}
