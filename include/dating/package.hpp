#pragma once
#include "dating/json.hpp"
#include <filesystem>
#include <fstream>
#include <tuple>
#include <functional>

namespace dating {
inline constexpr std::uint64_t max_pack_index=8u*1024u*1024u,max_pack_data=512u*1024u*1024u;
inline constexpr std::size_t max_pack_files=20000;
std::string sha256(std::string_view bytes);
bool valid_pack_name(std::string_view name);
bool valid_digest(std::string_view hash);
struct PackEntry {
 std::uint64_t offset,length;std::string digest;
 auto operator<=>(const PackEntry&) const=default;
};
class Pack {
 std::ifstream file_;std::uint64_t base_=0,size_=0;std::string kind_;
 std::map<std::string,PackEntry,std::less<>> entries_;
 void stream(const PackEntry&,const std::function<void(std::string_view)>& sink);
public:
 explicit Pack(const std::filesystem::path& path);
 const std::string& kind() const{return kind_;}
 const auto& entries() const{return entries_;}
 bool contains(std::string_view path) const{return entries_.contains(path);}
 // Only trusted host chooses a path and read cap. Never extract a package to disk.
 std::string read(std::string_view name,std::uint64_t cap=2u*1024u*1024u);
 // Stream through bounded chunks and verify length and SHA-256. Sink is host-only.
 void stream_entry(std::string_view name,const std::function<void(std::string_view)>& sink);
 void verify();
 // Digest of the entire opened, stable package, including its index.
 std::string fingerprint();
};
}
