#pragma once
#include "dating/content.hpp"
#include <filesystem>
#include <functional>
namespace dating::detail {
namespace fs=std::filesystem;
inline constexpr std::uint64_t max_pack_bytes=max_pack_data+max_pack_index+16;
using Sink=std::function<void(std::string_view)>;
// All paths are trusted host selections, never supplied by a mod. Reject
// static redirection, links and non-regular files; require private stable roots.
fs::path absolute_checked(const fs::path&);
void require_directory(const fs::path&);
void ensure_directory(const fs::path&);
bool regular_exists(const fs::path&);
void require_regular(const fs::path&);
std::string fingerprint_file(const fs::path&,std::uint64_t cap=max_pack_bytes);
void copy_file_bounded(const fs::path&,const fs::path&);
void flush_file(const fs::path&);
std::string read_file_bounded(const fs::path&,std::uint64_t cap);
void write_staged_file(const fs::path&,std::string_view,std::uint64_t cap);
class Stage {
 fs::path path_;
public:
 explicit Stage(const fs::path&);
 ~Stage();
 Stage(const Stage&)=delete;Stage& operator=(const Stage&)=delete;
 const fs::path& path()const{return path_;}
};
// Publish only a digest-named verified file. Never replace a different blob.
void publish_blob(const fs::path& staged,const fs::path& target,std::string_view digest);
void build_mod_entries(const std::map<std::string,std::string,std::less<>>&,const fs::path& target);
void build_mod(const fs::path& source,const fs::path& target);
// Sources are digest-named cache blobs; lock document is the version-1 schema.
void build_profile(const fs::path& cache,const Json& lock,const fs::path& target);
}
