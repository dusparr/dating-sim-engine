"""Host-side candidate resolution; not a scheduler."""
from tools.tags import identifier
def candidates(tags,locations,character,selector):
    if not isinstance(selector,dict) or not set(selector)<= {"location","all_tags","any_tags","exclude_tags","allow_all"}:raise ValueError("selector")
    if "allow_all" in selector and type(selector["allow_all"]) is not bool:raise ValueError("allow_all")
    filters={k:selector[k] for k in ("all_tags","any_tags","exclude_tags") if k in selector}
    if "location" in selector:
        identifier(selector["location"])
        ids=[selector["location"]] if tags.matches(selector["location"],**filters) else []
    else:ids=tags.find(**filters,allow_all=selector.get("allow_all",False))
    result=[]
    for id in ids:
        loc=locations.get(id)
        if loc is None or not loc.get("allow_ambient",False):continue
        if tags.matches(character,all_tags=loc.get("required_character_tags",[]),exclude_tags=loc.get("excluded_character_tags",[])):
            result.append(id)
    return result
