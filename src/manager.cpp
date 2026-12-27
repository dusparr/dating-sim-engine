#include "dating/manager.hpp"
#include "dating/detail/manager_files.hpp"
#include <sqlite3.h>
#include <algorithm>
#include <set>

namespace dating {
namespace fs=std::filesystem;
namespace {
constexpr std::size_t installed_limit=512, manifest_limit=1024u*1024u, catalog_bytes=16u*1024u*1024u;
constexpr std::int64_t compiled_limit=1024;
constexpr int schema_version=3;
constexpr std::size_t save_limit=1024u*1024u,slot_limit=256;
std::string utf8_path(const fs::path& p){auto u=p.u8string();return {u.begin(),u.end()};}
void require_sql(sqlite3* db,int result){
 if(result!=SQLITE_OK)throw Error(std::string("manager database: ")+(db?sqlite3_errmsg(db):"cannot allocate connection"));
}
struct Database {
 sqlite3* handle=nullptr;
 explicit Database(const fs::path& path){
  // Never open a mod-specified database. Validate SQLite's conventional
  // sidecars before use; the entire manager root is a trusted private directory.
  (void)detail::regular_exists(path);
  for(auto extension:{"-journal","-wal","-shm"}){
   auto side=path;side+=extension;(void)detail::regular_exists(side);
  }
  if(sqlite3_libversion_number()<3035000)throw Error("SQLite 3.35 or newer required");
  int rc=sqlite3_open_v2(utf8_path(path).c_str(),&handle,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE|SQLITE_OPEN_NOFOLLOW,nullptr);
  try{
   require_sql(handle,rc);
   require_sql(handle,sqlite3_busy_timeout(handle,5000));
   require_sql(handle,sqlite3_db_config(handle,SQLITE_DBCONFIG_DEFENSIVE,1,nullptr));
   require_sql(handle,sqlite3_db_config(handle,SQLITE_DBCONFIG_TRUSTED_SCHEMA,0,nullptr));
   require_sql(handle,sqlite3_db_config(handle,SQLITE_DBCONFIG_ENABLE_LOAD_EXTENSION,0,nullptr));
   sqlite3_limit(handle,SQLITE_LIMIT_LENGTH,2*1024*1024);
   exec("PRAGMA foreign_keys=ON; PRAGMA journal_mode=DELETE; PRAGMA synchronous=FULL;");
  }catch(...){if(handle)sqlite3_close(handle);handle=nullptr;throw;}
 }
 ~Database(){if(handle)sqlite3_close(handle);}
 Database(const Database&)=delete;Database& operator=(const Database&)=delete;
 void exec(const char* sql){require_sql(handle,sqlite3_exec(handle,sql,nullptr,nullptr,nullptr));}
};
struct Statement {
 sqlite3* db;sqlite3_stmt* stmt=nullptr;
 Statement(Database& d,const char* sql):db(d.handle){require_sql(db,sqlite3_prepare_v2(db,sql,-1,&stmt,nullptr));}
 ~Statement(){if(stmt)sqlite3_finalize(stmt);}
 Statement(const Statement&)=delete;Statement& operator=(const Statement&)=delete;
 void text(int pos,std::string_view value){
  if(value.size()>manifest_limit)throw Error("database text budget");
  require_sql(db,sqlite3_bind_text(stmt,pos,value.data(),static_cast<int>(value.size()),SQLITE_TRANSIENT));
 }
 void integer(int pos,std::int64_t value){require_sql(db,sqlite3_bind_int64(stmt,pos,value));}
 bool row(){
  auto rc=sqlite3_step(stmt);if(rc==SQLITE_ROW)return true;if(rc==SQLITE_DONE)return false;
  require_sql(db,rc);throw Error("database step");
 }
 void done(){if(row())throw Error("unexpected database row");}
 std::string text(int col)const{
  if(sqlite3_column_type(stmt,col)!=SQLITE_TEXT)throw Error("database text type");
  auto* p=sqlite3_column_text(stmt,col);auto n=sqlite3_column_bytes(stmt,col);
  if(!p||n<0||static_cast<std::size_t>(n)>manifest_limit)throw Error("database text budget");
  return {reinterpret_cast<const char*>(p),static_cast<std::size_t>(n)};
 }
 std::int64_t integer(int col)const{
  if(sqlite3_column_type(stmt,col)!=SQLITE_INTEGER)throw Error("database integer type");
  return sqlite3_column_int64(stmt,col);
 }
};
struct Transaction {
 Database& db;bool committed=false;
 explicit Transaction(Database& d):db(d){db.exec("BEGIN IMMEDIATE");}
 ~Transaction(){if(!committed)try{db.exec("ROLLBACK");}catch(...){}}
 void commit(){db.exec("COMMIT");committed=true;}
};
std::int64_t scalar(Database& db,const char* sql){Statement s(db,sql);if(!s.row())throw Error("missing database scalar");auto n=s.integer(0);if(s.row())throw Error("duplicate database scalar");return n;}
void init_schema(Database& db){
 Transaction transaction(db);auto version=scalar(db,"PRAGMA user_version");
 if(version==0){
  if(scalar(db,"SELECT count(*) FROM sqlite_master WHERE name NOT LIKE 'sqlite_%'")!=0)throw Error("unrecognized manager database");
  db.exec(
   "CREATE TABLE packages(digest TEXT PRIMARY KEY NOT NULL,id TEXT NOT NULL,version TEXT NOT NULL,manifest TEXT NOT NULL,UNIQUE(id,version));"
   "CREATE TABLE dependencies(digest TEXT NOT NULL REFERENCES packages(digest) ON DELETE CASCADE,target TEXT NOT NULL,constraint_text TEXT NOT NULL,PRIMARY KEY(digest,target,constraint_text));"
   "CREATE INDEX dependencies_target ON dependencies(target,digest);"
   "CREATE TABLE compiled(lock_digest TEXT PRIMARY KEY NOT NULL,profile_digest TEXT NOT NULL);"
   "CREATE TABLE active(slot INTEGER PRIMARY KEY CHECK(slot=1),digest TEXT NOT NULL,start TEXT NOT NULL,seed INTEGER NOT NULL);"
   "PRAGMA user_version=1;"
  );
  version=1;
 }
 if(version==1){
  db.exec("CREATE TABLE save_slots(name TEXT PRIMARY KEY NOT NULL,digest TEXT NOT NULL,profile_digest TEXT NOT NULL);"
          "PRAGMA user_version=2;");
  version=2;
 }
 if(version==2){
  db.exec("CREATE TABLE remote_mods(source_key TEXT PRIMARY KEY NOT NULL,id TEXT NOT NULL,version TEXT NOT NULL,body TEXT NOT NULL);"
          "CREATE INDEX remote_identity ON remote_mods(id,version);"
          "CREATE TABLE registry_state(slot INTEGER PRIMARY KEY CHECK(slot=1),body TEXT NOT NULL);"
          "CREATE TABLE loadouts(name TEXT PRIMARY KEY NOT NULL,profile_digest TEXT NOT NULL,start TEXT NOT NULL,seed INTEGER NOT NULL,lock_json TEXT NOT NULL);"
          "PRAGMA user_version=3;");
 }else if(version!=schema_version)throw Error("unsupported manager database schema");
 transaction.commit();
}
InstalledMod read_package(const fs::path& path){
 detail::require_regular(path);Pack pack(path);
 if(pack.kind()!="mod")throw Error("install requires mod package");
 auto digest=pack.fingerprint();pack.verify();auto manifest=parse_manifest(parse_json(pack.read("manifest.json",manifest_limit)));
 return {std::move(manifest),std::move(digest)};
}
std::vector<InstalledMod> rows(Statement& s){
 std::vector<InstalledMod> out;std::size_t bytes=0;
 while(s.row()){
  if(out.size()>=installed_limit)throw Error("installed catalog count");
  auto digest=s.text(0),id=s.text(1),version=s.text(2),body=s.text(3);
  if(!valid_digest(digest)||body.size()>catalog_bytes-bytes)throw Error("installed catalog budget");
  bytes+=body.size();auto m=parse_manifest(parse_json(body));
  if(m.id!=id||m.version!=version)throw Error("installed catalog identity");
  out.push_back({std::move(m),std::move(digest)});
 }
 std::sort(out.begin(),out.end(),[](const auto& a,const auto& b){
  if(a.manifest.id!=b.manifest.id)return a.manifest.id<b.manifest.id;
  return Version(a.manifest.version)>Version(b.manifest.version);
 });
 return out;
}
void insert(Database& db,const InstalledMod& mod){
 // Reject an ambiguous mod identity instead of silently overwriting its origin.
 auto body=dump_json_ascii(mod.manifest.source);
 {
  Statement get(db,"SELECT digest,manifest FROM packages WHERE id=?1 AND version=?2");
  get.text(1,mod.manifest.id);get.text(2,mod.manifest.version);
  if(get.row()){
   if(get.text(0)!=mod.digest||parse_json(get.text(1))!=mod.manifest.source)throw Error("ambiguous installed mod version");
   return;
  }
 }
 if(scalar(db,"SELECT count(*) FROM packages")>=static_cast<std::int64_t>(installed_limit))throw Error("installed catalog count");
 auto used=scalar(db,"SELECT coalesce(sum(length(manifest)),0) FROM packages");
 if(used<0||static_cast<std::uint64_t>(used)>catalog_bytes||body.size()>catalog_bytes-static_cast<std::uint64_t>(used))
  throw Error("installed catalog bytes");
 Statement add(db,"INSERT INTO packages(digest,id,version,manifest) VALUES(?1,?2,?3,?4)");
 add.text(1,mod.digest);add.text(2,mod.manifest.id);add.text(3,mod.manifest.version);add.text(4,body);add.done();
 for(auto& dep:mod.manifest.dependencies){
  Statement edge(db,"INSERT OR IGNORE INTO dependencies(digest,target,constraint_text) VALUES(?1,?2,?3)");
  edge.text(1,mod.digest);edge.text(2,dep.id);edge.text(3,dep.constraint);edge.done();
 }
}
void check_slot(std::string_view slot){
 if(slot.empty()||slot.size()>64||!std::all_of(slot.begin(),slot.end(),[](char c){
  return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-';
 }))throw Error("invalid save slot name");
}
SaveSlot slot_row(Statement& s){
 SaveSlot result{s.text(0),s.text(1),s.text(2)};
 check_slot(result.name);
 if(!valid_digest(result.digest)||!valid_digest(result.profile))throw Error("save slot identity");
 return result;
}
Json lock_doc(const std::vector<InstalledMod>& mods){
 Json::Array selected;for(auto& mod:mods)selected.push_back(mod.summary());
 return Json(Json::Object{{"packages",Json(std::move(selected))},{"schema_version",Json(std::int64_t(1))}});
}
bool is_prefix_directory(const fs::path& ancestor,fs::path child){
 for(;;){
  if(fs::equivalent(ancestor,child))return true;
  auto parent=child.parent_path();if(parent==child||parent.empty())return false;child=std::move(parent);
 }
}
}
struct ModManager::Impl {
 fs::path root,cache,profiles,save_dir;
 std::unique_ptr<Database> db;
 explicit Impl(const fs::path& dir):root(detail::absolute_checked(dir)),cache(root/"packages"),profiles(root/"compiled"),save_dir(root/"saves"){
  if(root==root.root_path())throw Error("manager requires dedicated directory");
  detail::ensure_directory(root);detail::ensure_directory(cache);detail::ensure_directory(profiles);detail::ensure_directory(save_dir);
  db=std::make_unique<Database>(root/"manager.sqlite");init_schema(*db);
 }
 void check_paths()const{
  detail::require_directory(root);detail::require_directory(cache);detail::require_directory(profiles);detail::require_directory(save_dir);
  detail::require_regular(root/"manager.sqlite");
 }
 std::vector<InstalledMod> all()const{
  check_paths();Statement s(*db,"SELECT digest,id,version,manifest FROM packages LIMIT 513");return rows(s);
 }
 std::vector<InstalledMod> select(const Roots& roots)const{
  auto items=all();std::vector<Manifest> manifests;std::map<std::pair<std::string,std::string>,std::string> hashes;
  for(auto& item:items){
   if(!hashes.emplace(std::pair{item.manifest.id,item.manifest.version},item.digest).second)throw Error("ambiguous installed identity");
   manifests.push_back(item.manifest);
  }
  auto selected=resolve_dependencies(manifests,roots);std::vector<InstalledMod> out;
  for(auto& [id,manifest]:selected)out.push_back({manifest,hashes.at({id,manifest.version})});
  return out;
 }
 InstalledMod accept(const fs::path& staged){
  auto mod=read_package(staged);
  check_paths();Transaction t(*db);insert(*db,mod);
  detail::publish_blob(staged,cache/(mod.digest+".dsmod"),mod.digest);t.commit();return mod;
 }
 ActiveProfile active_row()const{
  check_paths();Statement s(*db,"SELECT digest,start,seed FROM active WHERE slot=1");
  if(!s.row())throw Error("no active profile");
  ActiveProfile out{s.text(0),s.text(1),s.integer(2)};
  if(!valid_digest(out.digest)||out.start.empty()||out.start.size()>128||s.row())throw Error("active profile metadata");
  return out;
 }
 SaveSlot slot(std::string_view name)const{
  check_slot(name);check_paths();
  Statement s(*db,"SELECT name,digest,profile_digest FROM save_slots WHERE name=?1");s.text(1,name);
  if(!s.row())throw Error("unknown save slot");
  auto result=slot_row(s);if(result.name!=name||s.row())throw Error("save slot identity");return result;
 }
 std::string read_save(const SaveSlot& slot)const{
  auto raw=detail::read_file_bounded(save_dir/(slot.digest+".json"),save_limit);
  if(sha256(raw)!=slot.digest)throw Error("save blob digest mismatch");
  return raw;
 }
 LifeGame decode(std::string_view profile,std::string_view raw,bool allow_vault=false)const{
  auto path=profile_path(profile);detail::require_regular(path);
  Pack p(path);if(p.fingerprint()!=profile)throw Error("save profile digest mismatch");
  return LifeGame::restore(p,raw,allow_vault);
 }
 SaveSlot store_save(std::string_view name,std::string_view profile,std::string_view raw,bool allow_vault,bool require_new=false){
  check_slot(name);if(!valid_digest(profile)||raw.size()>save_limit)throw Error("save input budget or identity");
  check_paths();Transaction tx(*db);
  // Replay the entire journal on the pinned profile identity before publishing.
  // This never reads or writes the player-authorized external data vault.
  auto restored=decode(profile,raw,allow_vault);auto canonical=restored.save();
  auto digest=sha256(canonical);
  {
   Statement existing(*db,"SELECT name FROM save_slots WHERE name=?1");existing.text(1,name);
   bool exists=existing.row();if(exists&&require_new)throw Error("migration destination already exists");
   if(!exists&&scalar(*db,"SELECT count(*) FROM save_slots")>=static_cast<std::int64_t>(slot_limit))
    throw Error("save slot count");
  }
  detail::Stage stage(save_dir);auto staged=stage.path()/"save.json";
  detail::write_staged_file(staged,canonical,save_limit);
  detail::publish_blob(staged,save_dir/(digest+".json"),digest);
  Statement put(*db,"INSERT OR REPLACE INTO save_slots(name,digest,profile_digest) VALUES(?1,?2,?3)");
  put.text(1,name);put.text(2,digest);put.text(3,profile);put.done();tx.commit();
  return {std::string(name),std::move(digest),std::string(profile)};
 }
 Json profile_lock(std::string_view digest)const{
  auto path=profile_path(digest);detail::require_regular(path);Pack pack(path);
  if(pack.fingerprint()!=digest||pack.kind()!="profile")throw Error("profile digest mismatch");
  auto doc=parse_json(pack.read("profile.json",manifest_limit));return doc.at("lock");
 }
 std::vector<RemoteMod> remote()const{
  check_paths();Statement s(*db,"SELECT body FROM remote_mods LIMIT 513");std::vector<RemoteMod> result;std::size_t bytes=0;
  while(s.row()){auto body=s.text(0);if(result.size()>=512||body.size()>catalog_bytes-bytes)throw Error("remote catalog budget");bytes+=body.size();result.push_back(parse_remote(parse_json(body)));}
  return result;
 }
 Json plan_remote(const Roots& roots)const{
  auto local=all();auto remote_rows=remote();std::map<std::pair<std::string,std::string>,Json> candidates;
  std::vector<Manifest> manifests;
  for(auto& r:remote_rows){
   auto k=std::pair{r.manifest.id,r.manifest.version};auto row=Json(Json::Object{{"id",Json(k.first)},{"version",Json(k.second)},{"source",r.document()}});
   if(!candidates.emplace(k,row).second)throw Error("ambiguous registry origin");
   manifests.push_back(r.manifest);
  }
  for(auto& l:local){
   auto key=std::pair{l.manifest.id,l.manifest.version};
   if(auto it=candidates.find(key);it!=candidates.end()){
    auto r=parse_remote(it->second.at("source"));
    if(r.manifest.source!=l.manifest.source||(!r.digest.empty()&&r.digest!=l.digest))throw Error("remote/local identity conflict");
    it->second=Json(Json::Object{{"id",Json(key.first)},{"version",Json(key.second)},{"installed",Json(l.digest)}});
   }else{manifests.push_back(l.manifest);candidates.emplace(key,Json(Json::Object{{"id",Json(key.first)},{"version",Json(key.second)},{"installed",Json(l.digest)}}));}
  }
  Json::Array rows;for(auto& [id,m]:resolve_dependencies(manifests,roots))rows.push_back(candidates.at({id,m.version}));
  Json body(std::move(rows));return Json(Json::Object{{"token",Json(sha256(dump_json_ascii(body)))},{"packages",body}});
 }
 Json loadout_row(Statement& s)const{
  auto name=s.text(0),digest=s.text(1),start=s.text(2);auto seed=s.integer(3);auto lock=parse_json(s.text(4));check_slot(name);if(!valid_digest(digest))throw Error("loadout digest");
  return Json(Json::Object{{"name",Json(name)},{"profile",Json(digest)},{"start",Json(start)},{"seed",Json(seed)},{"lock",lock}});
 }
 Json get_loadout(std::string_view name)const{
  check_slot(name);check_paths();Statement s(*db,"SELECT name,profile_digest,start,seed,lock_json FROM loadouts WHERE name=?1");s.text(1,name);
  if(!s.row())throw Error("unknown loadout");
  return loadout_row(s);
 }
 fs::path profile_path(std::string_view digest)const{
  if(!valid_digest(digest))throw Error("invalid profile digest");
  return profiles/(std::string(digest)+".dspack");
 }
};
Json InstalledMod::summary()const{return Json(Json::Object{{"id",Json(manifest.id)},{"version",Json(manifest.version)},{"sha256",Json(digest)}});}
Json SaveSlot::summary()const{return Json(Json::Object{{"name",Json(name)},{"sha256",Json(digest)},{"profile_sha256",Json(profile)}});}
Json ActiveProfile::summary()const{return Json(Json::Object{{"sha256",Json(digest)},{"start",Json(start)},{"seed",Json(seed)}});}
Json installed_summaries(const std::vector<InstalledMod>& mods){Json::Array result;for(auto& m:mods)result.push_back(m.summary());return Json(std::move(result));}
ModManager::ModManager(const fs::path& root):impl_(std::make_unique<Impl>(root)){}
ModManager::~ModManager()=default;
InstalledMod ModManager::install(const fs::path& path){
 impl_->check_paths();detail::Stage stage(impl_->cache);auto staged=stage.path()/"input.dsmod";
 detail::copy_file_bounded(path,staged);return impl_->accept(staged);
}
InstalledMod ModManager::install_directory(const fs::path& path){
 impl_->check_paths();auto source=detail::absolute_checked(path);detail::require_directory(source);
 if(is_prefix_directory(source,impl_->root)||is_prefix_directory(impl_->root,source))throw Error("source directory overlaps manager root");
 detail::Stage stage(impl_->cache);auto staged=stage.path()/"input.dsmod";detail::build_mod(source,staged);return impl_->accept(staged);
}
std::vector<InstalledMod> ModManager::refresh(){
 auto& p=*impl_;p.check_paths();Transaction t(*p.db);std::vector<InstalledMod> mods;std::size_t visited=0,bytes=0;
 for(auto& entry:fs::directory_iterator(p.cache)){
  if(++visited>installed_limit*2)throw Error("cache entry budget");
  auto path=entry.path();if(path.extension()!=".dsmod")continue;
  if(mods.size()>=installed_limit)throw Error("installed catalog count");
  auto stem=utf8_path(path.stem());if(!valid_digest(stem))throw Error("invalid cache filename");
  auto mod=read_package(path);if(mod.digest!=stem)throw Error("cache digest mismatch");
  auto length=dump_json_ascii(mod.manifest.source).size();if(length>catalog_bytes-bytes)throw Error("cache catalog byte budget");bytes+=length;
  mods.push_back(std::move(mod));
 }
 p.db->exec("DELETE FROM dependencies; DELETE FROM packages;");
 for(auto& mod:mods)insert(*p.db,mod);
 auto out=p.all();t.commit();return out;
}
std::vector<InstalledMod> ModManager::installed()const{return impl_->all();}
std::vector<InstalledMod> ModManager::versions(std::string_view id)const{
 if(!valid_mod_id(id))throw Error("invalid mod id");
 impl_->check_paths();Statement s(*impl_->db,"SELECT digest,id,version,manifest FROM packages WHERE id=?1 LIMIT 513");s.text(1,id);return rows(s);
}
std::vector<InstalledMod> ModManager::dependents(std::string_view id)const{
 if(!valid_mod_id(id))throw Error("invalid mod id");
 impl_->check_paths();Statement s(*impl_->db,"SELECT DISTINCT p.digest,p.id,p.version,p.manifest FROM dependencies d JOIN packages p ON p.digest=d.digest WHERE d.target=?1 LIMIT 513");s.text(1,id);return rows(s);
}
std::vector<InstalledMod> ModManager::plan(const Roots& roots)const{return impl_->select(roots);}
Json ModManager::preview(const Roots& roots,std::string_view start,std::int64_t seed)const{
 auto& p=*impl_;p.check_paths();Json::Object report{{"ok",Json(false)}};std::string phase="resolve";
 try{
  auto selected=p.select(roots);report.emplace("packages",installed_summaries(selected));Json::Array edges;
  for(auto& mod:selected)for(auto& dep:mod.manifest.dependencies)edges.emplace_back(Json::Object{{"from",Json(mod.manifest.id)},{"to",Json(dep.id)},{"constraint",Json(dep.constraint)}});
  report.emplace("dependencies",Json(std::move(edges)));
  phase="package verification";auto lock=lock_doc(selected);
  for(auto& mod:selected){
   auto path=p.cache/(mod.digest+".dsmod");detail::require_regular(path);Pack pack(path);
   if(pack.kind()!="mod"||pack.fingerprint()!=mod.digest||parse_manifest(parse_json(pack.read("manifest.json",manifest_limit))).source!=mod.manifest.source)throw Error("selected cache identity: "+mod.manifest.id);
  }
  phase="compile";detail::Stage stage(p.profiles);auto staged=stage.path()/"preview.dspack";detail::build_profile(p.cache,lock,staged);
  phase="content validation";Pack pack(staged);auto profile=dating::load_profile(pack);validate_assets(profile,pack);RuntimeWorld world(profile.world,seed);LifeContent content(world,profile.life);
  Json::Array scenarios;for(auto& [id,row]:content.records("starts"))scenarios.emplace_back(Json::Object{{"id",Json(id)},{"name",row.at("name")},{"location",row.at("location")}});
  report.emplace("scenarios",Json(std::move(scenarios)));
  Json::Object counts;for(auto& group:life_groups)counts.emplace(group,Json(static_cast<std::int64_t>(content.records(group).size())));
  report.emplace("counts",Json(std::move(counts)));
  if(!start.empty()){
   phase="scenario initialization";auto game=LifeGame(profile,start,seed,pack.fingerprint());report.emplace("checked_start",Json(std::string(start)));(void)game.player_view();
  }
  report["ok"]=Json(true);report.emplace("phase",Json("complete"));
 }catch(const std::exception& e){
  report.emplace("phase",Json(phase));report.emplace("error",Json(std::string(e.what()).substr(0,512)));
  if(phase=="resolve"){
   // Bounded factual hints, not a purported minimal unsatisfiable core.
   Json::Array hints;auto available=p.all();
   auto inspect=[&](const std::string& owner,const std::string& id,const std::string& constraint){
    if(hints.size()>=128)return;
    bool has_id=false,match=false;for(auto& m:available)if(m.manifest.id==id){has_id=true;match=match||version_matches(Version(m.manifest.version),constraint);}
    if(!match)hints.emplace_back(Json::Object{{"from",Json(owner)},{"id",Json(id)},{"constraint",Json(constraint)},{"reason",Json(has_id?"no matching installed version":"not installed")}});
   };
   try{for(auto& [id,c]:roots)inspect("requested",id,c);for(auto& m:available)for(auto& dep:m.manifest.dependencies)inspect(m.manifest.id,dep.id,dep.constraint);}catch(const std::exception&){}
   report.emplace("hints",Json(std::move(hints)));
  }
 }
 return Json(std::move(report));
}
ActiveProfile ModManager::activate(const Roots& roots,std::string_view start,std::int64_t seed){
 auto& p=*impl_;p.check_paths();Transaction t(*p.db);auto selected=p.select(roots);auto lock=lock_doc(selected);
 // Index metadata is not authority: validate selected source bytes, even when
 // a compiled profile already exists. No path ever comes from a mod manifest.
 for(auto& mod:selected){
  auto path=p.cache/(mod.digest+".dsmod");detail::require_regular(path);
  Pack pack(path);
  if(pack.kind()!="mod"||pack.fingerprint()!=mod.digest||
     parse_manifest(parse_json(pack.read("manifest.json",manifest_limit))).source!=mod.manifest.source)throw Error("selected cache identity");
 }
 auto key=sha256("container-v1:"+dump_json_ascii(lock));std::string digest;
 {
  Statement s(*p.db,"SELECT profile_digest FROM compiled WHERE lock_digest=?1");s.text(1,key);
  if(s.row()){digest=s.text(0);if(!valid_digest(digest))throw Error("compiled index digest");}
 }
 if(!digest.empty()&&detail::regular_exists(p.profile_path(digest))){
  Pack pack(p.profile_path(digest));
  if(pack.fingerprint()!=digest||parse_json(pack.read("profile.json",manifest_limit)).at("lock")!=lock)throw Error("compiled cache integrity");
  (void)LifeGame::from_pack(pack,start,seed);
 }else{
  detail::Stage stage(p.profiles);auto staged=stage.path()/"profile.dspack";detail::build_profile(p.cache,lock,staged);
  std::string actual;
  {Pack pack(staged);actual=pack.fingerprint();(void)LifeGame::from_pack(pack,start,seed);}
  if(!digest.empty()&&digest!=actual)throw Error("compiled profile is not reproducible");
  if(digest.empty()&&scalar(*p.db,"SELECT count(*) FROM compiled")>=compiled_limit)throw Error("compiled profile index budget");
  digest=actual;detail::publish_blob(staged,p.profile_path(digest),digest);
  Statement put(*p.db,"INSERT OR REPLACE INTO compiled(lock_digest,profile_digest) VALUES(?1,?2)");put.text(1,key);put.text(2,digest);put.done();
 }
 Statement active(*p.db,"INSERT OR REPLACE INTO active(slot,digest,start,seed) VALUES(1,?1,?2,?3)");
 active.text(1,digest);active.text(2,start);active.integer(3,seed);active.done();t.commit();
 return {digest,std::string(start),seed};
}
ActiveProfile ModManager::active()const{
 auto info=impl_->active_row();auto path=impl_->profile_path(info.digest);
 if(detail::fingerprint_file(path)!=info.digest)throw Error("active profile digest mismatch");
 return info;
}
LifeGame ModManager::load()const{
 return load_profile(impl_->active_row());
}
LifeGame ModManager::load_profile(const ActiveProfile& info)const{
 auto path=impl_->profile_path(info.digest);detail::require_regular(path);
 Pack pack(path);if(pack.fingerprint()!=info.digest)throw Error("active profile digest mismatch");
 return LifeGame::from_pack(pack,info.start,info.seed);
}
std::vector<SaveSlot> ModManager::saves()const{
 impl_->check_paths();Statement s(*impl_->db,"SELECT name,digest,profile_digest FROM save_slots ORDER BY name LIMIT 257");
 std::vector<SaveSlot> out;
 while(s.row()){if(out.size()>=slot_limit)throw Error("save slot count");out.push_back(slot_row(s));}
 return out;
}
SaveSlot ModManager::save_game(std::string_view name,std::string_view profile,const LifeGame& game,bool require_new){
 // The live native game is already authorized for its in-memory vault, if
 // present. Arbitrary imported JSON cannot grant itself this permission.
 return impl_->store_save(name,profile,game.save(),game.vault_snapshot().has_value(),require_new);
}
LifeGame ModManager::rewind_game(std::string_view profile,const LifeGame& game,std::size_t keep)const{
 if(game.vault_snapshot()||keep>=game.journal().size())throw Error("rollback requires non-vault live session and earlier checkpoint");
 auto save=parse_json(game.save(),{save_limit,500000,64});
 auto candidate=load_profile({std::string(profile),save.at("start").as<std::string>(),save.at("seed").as<std::int64_t>()});
 if(candidate.fingerprint()!=game.fingerprint())throw Error("rollback profile changed");
 for(std::size_t i=0;i<keep;++i)candidate.command(game.journal()[i]);
 return candidate;
}
SaveSlot ModManager::import_save(std::string_view name,std::string_view profile,std::string_view raw){
 return impl_->store_save(name,profile,raw,false);
}
std::string ModManager::export_save(std::string_view name)const{
 return impl_->read_save(impl_->slot(name));
}
LifeGame ModManager::restore_save(std::string_view name,bool allow_vault,std::string_view expected_digest)const{
 auto slot=impl_->slot(name);if(!expected_digest.empty()&&slot.digest!=expected_digest)throw Error("save slot changed; reopen");
 auto raw=impl_->read_save(slot);
 return impl_->decode(slot.profile,raw,allow_vault);
}

namespace {
struct MigrationPlan {Json review;std::string save,profile;};
MigrationPlan migration_plan(const ModManager& manager,std::string_view source){
 auto sources=manager.saves();auto found=std::find_if(sources.begin(),sources.end(),[&](auto& s){return s.name==source;});
 if(found==sources.end())throw Error("unknown save slot");
 auto active=manager.active();Json::Object report{{"source",Json(std::string(source))},{"source_digest",Json(found->digest)},{"target_profile",Json(active.digest)},{"source_profile",Json(found->profile)}};
 std::string phase="verify source";std::int64_t index=0;
 try{
  auto raw=manager.export_save(source);if(sha256(raw)!=found->digest)throw Error("source changed; review again");
  auto save=parse_json(raw,{1024u*1024u,500000,64});
  if(!save.at("vault_initial").is<std::nullptr_t>())throw Error("vault-bearing saves require original profile and separate authorization");
  auto previous=manager.restore_save(source,false,found->digest);
  phase="initialize target";auto candidate=manager.load_profile({active.digest,save.at("start").as<std::string>(),save.at("seed").as<std::int64_t>()});
  phase="replay";for(auto& row:bounded_array(save.at("journal"),1024)){
   ++index;auto args=row.at("args").as<Json::Object>();if(!args.emplace("op",row.at("op")).second)throw Error("duplicate command op");candidate.command(Json(std::move(args)));
  }
  auto migrated=candidate.save();auto before=previous.snapshot().as<Json::Object>(),after=candidate.snapshot().as<Json::Object>();
  Json::Array changed;for(auto& [key,value]:before)if(!after.contains(key)||after.at(key)!=value)changed.emplace_back(key);
  report.emplace("ok",Json(true));report.emplace("commands",Json(index));report.emplace("changed_fields",Json(std::move(changed)));
  // Binds approval to exact source, target profile and replayed result, not a reusable authorization.
  auto token=sha256(dump_json_ascii(Json(Json::Array{Json(std::string(source)),Json(found->digest),Json(active.digest),Json(sha256(migrated))})));
  report.emplace("token",Json(token));return {Json(std::move(report)),std::move(migrated),active.digest};
 }catch(const std::exception& e){
  report.emplace("ok",Json(false));report.emplace("phase",Json(phase));report.emplace("command",Json(index));report.emplace("error",Json(std::string(e.what())));return {Json(std::move(report)),{},active.digest};
 }
}
}
Json ModManager::migration_preview(std::string_view source)const{return migration_plan(*this,source).review;}
SaveSlot ModManager::migrate_save(std::string_view source,std::string_view destination,std::string_view token){
 auto plan=migration_plan(*this,source);
 if(!plan.review.at("ok").as<bool>()||!valid_digest(token)||plan.review.at("token").as<std::string>()!=token)throw Error("migration changed or failed; review again");
 return impl_->store_save(destination,plan.profile,plan.save,false,true);
}

Json ModManager::update_registry(std::string_view repository,const RegistryFetch& fetch){
 auto snapshot=discover_github(repository,fetch);auto& p=*impl_;p.check_paths();Transaction t(*p.db);
 p.db->exec("DELETE FROM remote_mods");
 for(auto& mod:snapshot.mods){
  auto key=mod.repository_id+":"+mod.commit+":"+mod.path;auto body=dump_json_ascii(mod.document());
  Statement s(*p.db,"INSERT INTO remote_mods(source_key,id,version,body) VALUES(?1,?2,?3,?4)");s.text(1,key);s.text(2,mod.manifest.id);s.text(3,mod.manifest.version);s.text(4,body);s.done();
 }
 Json info(Json::Object{{"repository",Json(std::string(repository))},{"catalogs",Json(static_cast<std::int64_t>(snapshot.catalogs))},{"edges",Json(static_cast<std::int64_t>(snapshot.edges))},{"requests",Json(static_cast<std::int64_t>(snapshot.requests))}});
 Statement put(*p.db,"INSERT OR REPLACE INTO registry_state(slot,body) VALUES(1,?1)");put.text(1,dump_json_ascii(info));put.done();t.commit();return info;
}
Json ModManager::registry()const{
 auto& p=*impl_;p.check_paths();Json info;Statement s(*p.db,"SELECT body FROM registry_state WHERE slot=1");if(s.row())info=parse_json(s.text(0));
 Json::Array rows;for(auto& m:p.remote())rows.push_back(m.document());return Json(Json::Object{{"info",info},{"mods",Json(std::move(rows))}});
}
Json ModManager::remote_plan(const Roots& roots)const{return impl_->plan_remote(roots);}
Json ModManager::install_remote(const Roots& roots,std::string_view token,const RegistryFetch& fetch){
 auto& p=*impl_;auto plan=p.plan_remote(roots);if(plan.at("token").as<std::string>()!=token)throw Error("download plan changed; review again");
 struct Pending{std::unique_ptr<detail::Stage> stage;InstalledMod mod;};
 std::vector<Pending> pending;std::uint64_t total=0;std::size_t calls=0;
 auto limited=[&](const std::string& url,std::size_t cap){
  if(++calls>2048||total>=256u*1024u*1024u)throw Error("download batch budget");
  auto allowed=std::min<std::uint64_t>(cap,256u*1024u*1024u-total);auto bytes=fetch(url,static_cast<std::size_t>(allowed));
  if(bytes.size()>allowed)throw Error("download batch byte budget");
  total+=bytes.size();return bytes;
 };
 for(auto& row:plan.at("packages").as<Json::Array>())if(auto source=row.get("source")){
  auto remote=parse_remote(*source);auto stage=std::make_unique<detail::Stage>(p.cache);auto path=stage->path()/"input.dsmod";
  if(remote.package.empty())detail::build_mod_entries(fetch_source(remote,limited),path);
  else detail::write_staged_file(path,fetch_package(remote,limited),128u*1024u*1024u);
  auto mod=read_package(path);if(mod.manifest.source!=remote.manifest.source||(!remote.digest.empty()&&mod.digest!=remote.digest))throw Error("downloaded package identity mismatch");
  pending.push_back({std::move(stage),std::move(mod)});
 }
 Transaction tx(*p.db);if(p.plan_remote(roots)!=plan)throw Error("download plan changed before commit");
 for(auto& item:pending)insert(*p.db,item.mod);
 for(auto& item:pending)detail::publish_blob(item.stage->path()/"input.dsmod",p.cache/(item.mod.digest+".dsmod"),item.mod.digest);
 tx.commit();return installed_summaries(p.all());
}
Json ModManager::loadouts()const{
 auto& p=*impl_;p.check_paths();Statement s(*p.db,"SELECT name,profile_digest,start,seed,lock_json FROM loadouts ORDER BY name LIMIT 129");Json::Array result;
 while(s.row()){if(result.size()>=128)throw Error("loadout count");result.push_back(p.loadout_row(s));}return Json(std::move(result));
}
Json ModManager::remember_loadout(std::string_view name){
 check_slot(name);auto& p=*impl_;p.check_paths();Transaction tx(*p.db);auto active=p.active_row();auto lock=p.profile_lock(active.digest);
 Statement exists(*p.db,"SELECT name FROM loadouts WHERE name=?1");exists.text(1,name);if(!exists.row()&&scalar(*p.db,"SELECT count(*) FROM loadouts")>=128)throw Error("loadout count");
 Statement s(*p.db,"INSERT OR REPLACE INTO loadouts(name,profile_digest,start,seed,lock_json) VALUES(?1,?2,?3,?4,?5)");
 s.text(1,name);s.text(2,active.digest);s.text(3,active.start);s.integer(4,active.seed);s.text(5,dump_json_ascii(lock));s.done();tx.commit();return p.get_loadout(name);
}
ActiveProfile ModManager::activate_loadout(std::string_view name){
 auto& p=*impl_;auto row=p.get_loadout(name);auto digest=row.at("profile").as<std::string>();auto lock=row.at("lock");auto start=row.at("start").as<std::string>();auto seed=row.at("seed").as<std::int64_t>();
 // Saved loadouts retain the exact immutable compiled profile, independent of
 // later package removals or version upgrades. Validate before publish.
 Transaction tx(*p.db);if(p.get_loadout(name)!=row||p.profile_lock(digest)!=lock)throw Error("loadout changed");
 Pack pack(p.profile_path(digest));(void)LifeGame::from_pack(pack,start,seed);
 Statement s(*p.db,"INSERT OR REPLACE INTO active(slot,digest,start,seed) VALUES(1,?1,?2,?3)");s.text(1,digest);s.text(2,start);s.integer(3,seed);s.done();tx.commit();return {digest,start,seed};
}
void ModManager::forget_loadout(std::string_view name){check_slot(name);auto& p=*impl_;p.check_paths();Transaction tx(*p.db);(void)p.get_loadout(name);Statement s(*p.db,"DELETE FROM loadouts WHERE name=?1");s.text(1,name);s.done();tx.commit();}
void ModManager::forget_save(std::string_view name){check_slot(name);auto& p=*impl_;p.check_paths();Transaction tx(*p.db);(void)p.slot(name);Statement s(*p.db,"DELETE FROM save_slots WHERE name=?1");s.text(1,name);s.done();tx.commit();}
void ModManager::remove_package(std::string_view digest){
 if(!valid_digest(digest))throw Error("invalid package digest");
 auto& p=*impl_;p.check_paths();Transaction tx(*p.db);
 Statement exists(*p.db,"SELECT digest FROM packages WHERE digest=?1");exists.text(1,digest);if(!exists.row())throw Error("package not installed");
 {Statement active(*p.db,"SELECT digest FROM active WHERE slot=1");if(active.row()){auto lock=p.profile_lock(active.text(0));for(auto& row:lock.at("packages").as<Json::Array>())if(row.at("sha256").as<std::string>()==digest)throw Error("package belongs to active profile");}}
 auto path=p.cache/(std::string(digest)+".dsmod");if(detail::fingerprint_file(path)!=digest)throw Error("package digest mismatch");
 Statement s(*p.db,"DELETE FROM packages WHERE digest=?1");s.text(1,digest);s.done();
 if(!fs::remove(path))throw Error("package removal failed");
 tx.commit();
}
Json ModManager::cleanup(bool apply){
 auto& p=*impl_;p.check_paths();Transaction tx(*p.db);std::set<std::string> profiles,saves;
 {Statement s(*p.db,"SELECT digest FROM active UNION SELECT profile_digest FROM loadouts UNION SELECT profile_digest FROM save_slots");while(s.row()){auto digest=s.text(0);if(!valid_digest(digest))throw Error("protected profile digest");profiles.insert(digest);}}
 {Statement s(*p.db,"SELECT digest FROM save_slots");while(s.row()){auto digest=s.text(0);if(!valid_digest(digest))throw Error("protected save digest");saves.insert(digest);}}
 Json::Array candidates;std::uint64_t total=0;std::vector<std::pair<fs::path,std::string>> files;
 auto scan=[&](const fs::path& dir,std::string_view ext,const std::set<std::string>& keep){
  std::size_t count=0;for(auto& entry:fs::directory_iterator(dir)){
   if(++count>4096)throw Error("cleanup entry budget");
   auto path=entry.path();if(path.extension()!=ext)continue;auto digest=utf8_path(path.stem());if(!valid_digest(digest)||keep.contains(digest))continue;
   if(detail::fingerprint_file(path)!=digest)throw Error("cleanup candidate digest mismatch");
   auto bytes=fs::file_size(path);if(bytes>static_cast<std::uint64_t>(INT64_MAX)-total)throw Error("cleanup size budget");total+=bytes;
   files.emplace_back(path,digest);candidates.emplace_back(Json::Object{{"kind",Json(std::string(ext))},{"sha256",Json(digest)},{"bytes",Json(static_cast<std::int64_t>(bytes))}});
  }
 };
 scan(p.profiles,".dspack",profiles);scan(p.save_dir,".json",saves);
 if(apply)for(auto& [path,digest]:files){
  if(path.extension()==".dspack"){Statement s(*p.db,"DELETE FROM compiled WHERE profile_digest=?1");s.text(1,digest);s.done();}
  if(!fs::remove(path))throw Error("cache cleanup failed");
 }
 tx.commit();return Json(Json::Object{{"applied",Json(apply)},{"bytes",Json(static_cast<std::int64_t>(total))},{"files",Json(std::move(candidates))}});
}

std::string ModManager::asset_blob(std::string_view profile,std::string_view entry)const{
 if(!entry.starts_with("mods/")||(!entry.ends_with(".png")&&!entry.ends_with(".wav"))||!valid_pack_name(entry))throw Error("presentation asset identity");
 auto path=impl_->profile_path(profile);detail::require_regular(path);Pack pack(path);if(pack.fingerprint()!=profile)throw Error("presentation profile changed");
 return pack.read(entry,4u*1024u*1024u);
}
std::string ModManager::trusted_png(std::string_view profile,std::string_view entry)const{
 if(!entry.ends_with(".png"))throw Error("PNG asset required");
 auto raw=asset_blob(profile,entry);
 if(raw.size()<33||raw.substr(0,16)!=std::string("\x89PNG\r\n\x1a\n\x00\x00\x00\x0dIHDR",16))throw Error("PNG header rejected");
 auto dim=[&](int offset){std::uint32_t n=0;for(int i=0;i<4;++i)n=(n<<8)|static_cast<unsigned char>(raw[offset+i]);return n;};
 if(dim(16)<1||dim(16)>2048||dim(20)<1||dim(20)>2048)throw Error("PNG dimension budget");
 return raw;
}

}
