#pragma once
#include "dating/detail/manager_files.hpp"
#include <chrono>
namespace dating::detail {
inline void debug_log(const fs::path& root,std::string_view operation,std::string_view status,std::string_view message,std::int64_t duration=0)noexcept{
 try{
  auto base=absolute_checked(root);if(base==base.root_path())return;auto folder=base/"logs";ensure_directory(folder);auto path=folder/"engine-debug.jsonl",previous=folder/"engine-debug.previous.jsonl";
  if(regular_exists(path)&&fs::file_size(path)>1024u*1024u){if(regular_exists(previous))fs::remove(previous);fs::rename(path,previous);}
  std::string safe;for(unsigned char c:message.substr(0,300))safe+=c>=32&&c<127?static_cast<char>(c):'?';
  auto timestamp=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
  auto op=operation.size()<=40?std::string(operation):"invalid";
  if(op.find_first_not_of("abcdefghijklmnopqrstuvwxyz-")!=op.npos)op="invalid";
  auto line=dump_json_ascii(Json(Json::Object{{"unix_ms",Json(static_cast<std::int64_t>(timestamp))},{"operation",Json(op)},{"status",Json(std::string(status))},{"message",Json(safe)},{"duration_ms",Json(duration)}}));
  std::ofstream file(path,std::ios::binary|std::ios::app);file<<line<<'\n';file.flush();
 }catch(...){/* Diagnostic failures never change transaction results. */}
}
}
