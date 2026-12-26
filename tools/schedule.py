"""Deterministic daily placement using shared selectors and capacity."""
from copy import deepcopy
from hashlib import sha256
from tools.placement import candidates
from tools.tags import identifier

def validate_selector(selector):
    if not isinstance(selector, dict) or not set(selector) <= {
        "location", "all_tags", "any_tags", "exclude_tags", "allow_all"
    }:
        raise ValueError("selector fields")
    if "location" in selector:
        identifier(selector["location"])
    if type(selector.get("allow_all", False)) is not bool:
        raise ValueError("allow_all")
    from tools.tags import tag_name
    for k in ("all_tags", "any_tags", "exclude_tags"):
        group = selector.get(k, [])
        if not isinstance(group, list) or len(group) > 64:
            raise ValueError("selector group")
        for tag in group:
            tag_name(tag)
    if not (selector.get("location") or selector.get("all_tags") or
            selector.get("any_tags") or selector.get("allow_all")):
        raise ValueError("empty selector requires opt-in")

def validate_schedule(rules):
    if not isinstance(rules, list) or len(rules) > 32:
        raise ValueError("schedule budget")
    for r in rules:
        if not isinstance(r, dict) or not {"start", "end", "priority", "selector"} <= set(r) or not set(r) <= {"start", "end", "priority", "selector", "days"}:
            raise ValueError("schedule fields")
        if any(type(r[k]) is not int for k in ("start", "end", "priority")):
            raise ValueError("schedule integers")
        if not 0 <= r["start"] < r["end"] <= 1440 or not -1000 <= r["priority"] <= 1000:
            raise ValueError("schedule range")
        days = r.get("days", list(range(7)))
        if not isinstance(days,list) or not days or len(days)>7 or any(type(d) is not int or not 0<=d<=6 for d in days) or len(set(days))!=len(days):
            raise ValueError("schedule days")
        validate_selector(r["selector"])
    return deepcopy(rules)

def assignments(tags, locations, characters, positions, busy, tick, seed):
    """Compute one location per free character; busy actors retain placement."""
    minute = tick % 1440
    result = {c: positions.get(c) for c in characters if c in busy}
    occupancy = {loc: 0 for loc in locations}
    for loc in result.values():
        if loc in occupancy:
            occupancy[loc] += 1
    for character, definition in sorted(characters.items()):
        if character in busy:
            continue
        options = sorted(enumerate(definition["schedule"]), key=lambda x: (-x[1]["priority"], x[0]))
        chosen = None
        for i, r in options:
            if tick//1440%7 not in r.get("days",range(7)) or not r["start"] <= minute < r["end"]:
                continue
            eligible = [loc for loc in candidates(tags, locations, character, r["selector"])
                        if locations[loc]["world"] == definition["world"]
                        and occupancy[loc] < locations[loc]["capacity"]]
            if eligible:
                previous = positions.get(character)
                if previous in eligible:
                    chosen = previous
                else:
                    # Stable choice regardless of Python hash seed or input order.
                    chosen = min(eligible, key=lambda loc: (sha256(
                        f"{seed}|{tick//1440}|{character}|{i}|{loc}".encode()).digest(), loc))
                break
        result[character] = chosen
        if chosen is not None:
            occupancy[chosen] += 1
    return result
