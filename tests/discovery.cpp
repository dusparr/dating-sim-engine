#include "discovery.hpp"
#include <cassert>
int main(){
 using namespace dating;
 CatalogKey a{"1","commit","catalog.json"},b{"2","commit","catalog.json"};
 int calls=0;
 auto result=discover({a},[&](const CatalogKey& k){++calls;return k==a?std::vector{a,b}:std::vector{a};});
 assert(calls==2 && result.visited.size()==2 && result.edges.size()==3);
 auto bounded=discover({a},[&](const CatalogKey&){return std::vector{b};},1);
 assert(bounded.truncated && bounded.visited.size()==1);
}
