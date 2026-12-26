"""Validation for data-only world event rules."""
from copy import deepcopy
from tools.conditions import validate_condition, BIND
from tools.tags import identifier, tag_name
from tools.safe_script import validate_script

def reference(value):
    if not isinstance(value, str):
        raise ValueError("reference")
    if not BIND.fullmatch(value):
        identifier(value)

def binding(ref, context):
    return context.get(ref[1:]) if ref.startswith("$") else ref

def validate_effect(e):
    if not isinstance(e, dict):
        raise ValueError("effect")
    op = e.get("op")
    if op == "grant_tag" and set(e) == {"op", "entity", "tag", "duration"}:
        reference(e["entity"]); tag_name(e["tag"])
        if e["duration"] is not None and (type(e["duration"]) is not int or not 1 <= e["duration"] <= 525600):
            raise ValueError("duration")
    elif op == "revoke_tag" and set(e) == {"op", "entity", "tag"}:
        reference(e["entity"]); tag_name(e["tag"])
    elif op == "interrupt" and set(e) == {"op", "actor", "target", "activity", "kind", "policy"}:
        for k in ("actor", "target", "activity"): reference(e[k])
        identifier(e["kind"])
        if e["policy"] not in ("suspend", "replace"):
            raise ValueError("policy")
    elif op == "action" and set(e) == {"op", "actor", "target", "capability"}:
        reference(e["actor"]); reference(e["target"]); identifier(e["capability"])
    else:
        raise ValueError("effect opcode or fields")

def validate_rules(owner, rules):
    identifier(owner)
    if not isinstance(rules, list) or len(rules) > 128:
        raise ValueError("rule budget")
    ids = set()
    for r in rules:
        if not isinstance(r, dict) or not {"id", "trigger", "priority", "scope", "condition", "effects"} <= set(r) <= {"id", "trigger", "priority", "scope", "condition", "effects", "script"}:
            raise ValueError("rule fields")
        identifier(r["id"]); identifier(r["trigger"])
        if not r["id"].startswith(owner + ".") or r["id"] in ids:
            raise ValueError("rule namespace or duplicate")
        ids.add(r["id"])
        if type(r["priority"]) is not int or not -1000 <= r["priority"] <= 1000:
            raise ValueError("priority")
        if r["scope"] not in ("context", "nearby"):
            raise ValueError("scope")
        validate_condition(r["condition"])
        if "script" in r: validate_script(r["script"])
        if not isinstance(r["effects"], list) or len(r["effects"]) > 16:
            raise ValueError("effect budget")
        for effect in r["effects"]: validate_effect(effect)
    return [(owner, deepcopy(r)) for r in rules]
