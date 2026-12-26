#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace dating::detail {
// Trusted folder selection only; never exposed as a DSL capability.
// Windows path policy is independent of the build platform so it can be tested
// in the Linux regression suite. Runtime checks still require real Win32/NT I/O.
struct WindowsVaultPath {
 std::wstring root;
 std::vector<std::wstring> components;
};
WindowsVaultPath windows_vault_path(std::wstring_view path);
}
