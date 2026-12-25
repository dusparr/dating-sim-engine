#pragma once
#include <string>
#include <vector>
#include <set>
#include <deque>
#include <functional>
#include <stdexcept>
namespace dating {
struct CatalogKey {
 std::string repository_id, commit_sha, path;
 auto operator<=>(const CatalogKey&) const = default;
};
struct DiscoveryResult {
 std::set<CatalogKey> visited;
 std::set<std::pair<CatalogKey,CatalogKey>> edges;
 bool truncated=false;
};
inline DiscoveryResult discover(const std::vector<CatalogKey>& roots,
 const std::function<std::vector<CatalogKey>(const CatalogKey&)>& fetch,
 size_t limit=256, size_t max_depth=16, size_t max_refs=256) {
 DiscoveryResult result;
 std::deque<std::pair<CatalogKey,size_t>> pending;
 std::set<CatalogKey> scheduled;
 auto enqueue=[&](const CatalogKey& key,size_t depth){
  if(scheduled.contains(key)) return;
  if(depth>max_depth || scheduled.size()>=limit){result.truncated=true;return;}
  scheduled.insert(key); pending.emplace_back(key,depth);
 };
 for(const auto& root:roots) enqueue(root,0);
 while(!pending.empty()){
  auto [key,depth]=pending.front(); pending.pop_front();
  result.visited.insert(key);
  auto children=fetch(key);
  if(children.size()>max_refs) throw std::runtime_error("catalog reference budget exceeded");
  for(const auto& child:children){result.edges.emplace(key,child);enqueue(child,depth+1);}
 }
 return result;
}
}
