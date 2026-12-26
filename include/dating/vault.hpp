#pragma once
#include "dating/script.hpp"
#include <filesystem>
#include <array>

namespace dating {
inline constexpr std::size_t vault_keys=256,vault_bytes=256u*1024u,vault_value_bytes=16u*1024u;
Json vault_value(const Json&);
Json::Object validate_vault(const Json::Object&);

// Trusted native host service only. A mod never receives this object or any path.
// On POSIX and Windows, open the approved directory with no-follow and verify its identity.
// Unsupported platforms fail closed; no insecure fallback.
class DataVault {
 std::filesystem::path folder_;
 std::uint64_t device_=0,inode_=0;
#ifdef _WIN32
 std::array<unsigned char,16> windows_id_{};
#endif
public:
 explicit DataVault(const std::filesystem::path& approved_folder);
 static bool supported();
 Json::Object read()const;
 void write(const Json::Object& next,const Json::Object& expected)const;
};
}
