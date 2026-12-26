#pragma once
#include "dating/json.hpp"

namespace dating::detail {
#ifdef _WIN32
using CliChar=wchar_t;
#else
using CliChar=char;
#endif
// Use wide arguments on Windows for filesystem paths, and explicit ASCII
// conversion only for engine identifiers, flags and numeric arguments.
inline bool cli_flag(const CliChar* arg,std::string_view flag){
 const std::basic_string_view<CliChar> s(arg);
 if(s.size()!=flag.size())return false;
 for(std::size_t i=0;i<s.size();++i)if(s[i]!=static_cast<CliChar>(flag[i]))return false;
 return true;
}
inline std::string cli_ascii(const CliChar* arg){
 std::string result;
 for(auto c:std::basic_string_view<CliChar>(arg)){
  if(static_cast<unsigned long>(c)>127)throw Error("expected ASCII engine argument");
  result.push_back(static_cast<char>(c));
 }
 return result;
}
}
#ifdef _WIN32
#define DATING_CLI_MAIN int wmain(int argc,wchar_t** argv)
#else
#define DATING_CLI_MAIN int main(int argc,char** argv)
#endif
