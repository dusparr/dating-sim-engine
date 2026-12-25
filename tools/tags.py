"""Bounded universal tag store prototype; host supplies trusted owner IDs."""
import re
from tools.mechanics import KEY
TAG=re.compile(r"(?:[A-Z][A-Z0-9_]{0,63}|[a-z][a-z0-9_.]{0,127}:[A-Z][A-Z0-9_]{0,63})")
def identifier(x):
    if not isinstance(x,str) or not KEY.fullmatch(x): raise ValueError("identifier")
def tag_name(x):
    if not isinstance(x,str) or not TAG.fullmatch(x): raise ValueError("tag")
class Tags:
    def __init__(self):
        self._entities={}
        self._index={}
        self._count=0
        self.now=0
    def register(self,entity):
        identifier(entity)
        if entity in self._entities or len(self._entities)>=20000: raise ValueError("entity limit or duplicate")
        self._entities[entity]={}
    def unregister(self,entity):
        for tag,sources in list(self._entities[entity].items()):
            for owner in list(sources):
                self.revoke(entity,tag,owner)
        del self._entities[entity]
    def grant(self,entity,tag,owner,expires=None):
        identifier(owner);tag_name(tag)
        if expires is not None and (type(expires) is not int or not self.now<expires<=10**12): raise ValueError("expiry")
        grants=self._entities[entity]
        sources=grants.get(tag,{})
        if owner not in sources:
            if self._count>=200000 or len(sources)>=64 or (tag not in grants and len(grants)>=256): raise ValueError("grant budget")
            self._count+=1
        added=not sources
        grants.setdefault(tag,{})[owner]=expires
        self._index.setdefault(tag,set()).add(entity)
        return added
    def revoke(self,entity,tag,owner):
        grants=self._entities[entity];sources=grants.get(tag,{})
        if owner not in sources:return False
        del sources[owner];self._count-=1
        if sources:return False
        del grants[tag];self._index[tag].remove(entity)
        if not self._index[tag]:del self._index[tag]
        return True
    def advance(self,tick):
        if type(tick) is not int or not self.now<=tick<=10**12:raise ValueError("clock")
        self.now=tick;removed=[]
        for entity,grants in sorted(self._entities.items()):
            for tag,sources in sorted(grants.items()):
                for owner,expiry in sorted(sources.items()):
                    if expiry is not None and expiry<=tick and self.revoke(entity,tag,owner):removed.append((entity,tag))
        return removed
    def matches(self,entity,all_tags=(),any_tags=(),exclude_tags=()):
        for group in (all_tags,any_tags,exclude_tags):
            if not isinstance(group,(list,tuple)) or len(group)>64:raise ValueError("selector")
            for tag in group:tag_name(tag)
        if entity not in self._entities:return False
        tags=self._entities[entity]
        return all(t in tags for t in all_tags) and (not any_tags or any(t in tags for t in any_tags)) and not any(t in tags for t in exclude_tags)
    def find(self,all_tags=(),any_tags=(),exclude_tags=(),allow_all=False):
        if not all_tags and not any_tags and not allow_all:raise ValueError("unbounded selector requires opt-in")
        self.matches("",all_tags,any_tags,exclude_tags)
        if all_tags:
            candidates=set.intersection(*(self._index.get(t,set()) for t in all_tags))
        elif any_tags:
            candidates=set.union(*(self._index.get(t,set()) for t in any_tags))
        else:candidates=self._entities
        return sorted(e for e in candidates if self.matches(e,all_tags,any_tags,exclude_tags))
