"""Data-only world prototype: scheduling, proximity, tag events and activity reactions.

The host supplies approved policies, never executable mod callbacks.
"""
from collections import deque
from copy import deepcopy
from tools.tags import Tags, identifier, tag_name
from tools.conditions import evaluate
from tools.activities import Activities, Activity, Request
from tools.schedule import validate_schedule, assignments
from tools.world_rules import validate_rules, binding
from tools.dialogue import Dialogue
from tools.safe_script import run_script, Fuel

class World:
    MAX_EVENTS = 32
    MAX_WORK = 65536

    def __init__(self, definitions, *, seed=0, tag_permissions=(), action_permissions=(), interruption_permissions=(), shared_writes=False):
        # Trusted caller binds package identity to definitions and permissions.
        if not isinstance(definitions, dict) or len(definitions) > 128 or type(seed) is not int:
            raise ValueError("world budget")
        self.seed = seed
        if type(shared_writes) is not bool: raise ValueError("shared write policy")
        self.shared_writes = shared_writes
        self.mod_ids = frozenset(definitions)
        self.tags = Tags()
        self.activities = Activities()
        self.state = {}
        self.locations = {}
        self.characters = {}
        self.owners = {}
        self.positions = {}
        self.rules = []
        self.serial = 0
        self.conversations = {}
        self.tag_permissions = frozenset(tag_permissions) # (owner, entity, tag)
        self.action_permissions = frozenset(action_permissions) # (owner, actor, capability)
        self.interruption_permissions = frozenset(interruption_permissions) # (owner, actor, kind)
        for owner, data in sorted(definitions.items()):
            identifier(owner)
            if len(owner) > 100 or owner.split(".")[0] in ("runtime", "static", "host"):
                raise ValueError("reserved owner namespace")
            if not isinstance(data, dict) or set(data) != {"locations", "characters", "rules"}:
                raise ValueError("definition fields")
            for kind in ("locations", "characters"):
                if not isinstance(data[kind], list) or len(data[kind]) > 256:
                    raise ValueError("entity budget")
                for entity in data[kind]:
                    self._define(owner, kind, entity)
            rules = validate_rules(owner, data["rules"])
            if any(self._owner_of(r["id"]) != owner for _, r in rules):
                raise ValueError("rule belongs to another namespace")
            self.rules.extend(rules)
        if len(self.rules) > 256 or len(self.characters) > 512 or len(self.locations) > 512:
            raise ValueError("world definition budget")
        if len({rule["id"] for _, rule in self.rules}) != len(self.rules):
            raise ValueError("duplicate global rule ID")
        self.rules.sort(key=lambda pair: (-pair[1]["priority"], pair[1]["id"]))

    def _owner_of(self, identifier):
        return max((owner for owner in self.mod_ids if identifier.startswith(owner + ".")), key=len, default=None)

    def can_write_state(self, key, owner):
        resolved = self._owner_of(key)
        return resolved is not None if self.shared_writes else resolved == owner

    def _define(self, owner, kind, entity):
        common = {"id", "world", "tags"}
        fields = common | ({"allow_ambient", "capacity", "required_character_tags", "excluded_character_tags"}
                           if kind == "locations" else {"schedule"})
        if not isinstance(entity, dict) or set(entity) != fields:
            raise ValueError("entity fields")
        eid = entity["id"]
        identifier(eid); identifier(entity["world"])
        if self._owner_of(eid) != owner or eid in self.owners or eid.startswith("runtime."):
            raise ValueError("entity namespace")
        def validate_tags(group):
            if not isinstance(group, list) or len(group) > 64:
                raise ValueError("tags")
            for tag in group: tag_name(tag)
        validate_tags(entity["tags"])
        if kind == "locations":
            if type(entity["allow_ambient"]) is not bool or type(entity["capacity"]) is not int or not 1 <= entity["capacity"] <= 512:
                raise ValueError("location capacity")
            validate_tags(entity["required_character_tags"])
            validate_tags(entity["excluded_character_tags"])
        else:
            validate_schedule(entity["schedule"])
        self.tags.register(eid)
        for tag in entity["tags"]: self.tags.grant(eid, tag, "static." + owner)
        self.owners[eid] = owner
        getattr(self, kind)[eid] = deepcopy(entity)

    def _atomic(self, operation):
        working = deepcopy(self)
        result = operation(working)
        self.__dict__.update(working.__dict__)
        return result

    def _nearby(self, actor):
        location = self.positions.get(actor)
        if location is None:
            return []
        return sorted(c for c, loc in self.positions.items() if c != actor and loc == location)

    def start(self, activity, tags=()):
        def apply(w):
            if any(p not in w.characters for p in activity.participants):
                raise ValueError("unknown participant")
            locs = {w.positions.get(p) for p in activity.participants}
            if len(locs) != 1 or None in locs:
                raise ValueError("participants not colocated")
            if activity.id.startswith("runtime."):
                raise ValueError("reserved activity ID")
            w.activities.start(activity)
            w.tags.register(activity.id)
            for tag in tags: w.tags.grant(activity.id, tag, "host")
        return self._atomic(apply)

    def start_conversation(self, activity, owner, nodes, start, player, tags=(), context=None):
        """Start a host-approved dialogue; its cursor survives suspension."""
        identifier(owner)
        if owner not in self.mod_ids: raise ValueError("unknown dialogue owner")
        dialog = Dialogue(nodes)
        if start not in dialog.nodes or player not in activity.participants:
            raise ValueError("conversation start")
        # Author identity is supplied by host. Read state across mods, write only owned keys.
        def writes(actions):
            for a in actions:
                if a["op"] in ("set", "add") and not self.can_write_state(a["key"],owner):
                    raise ValueError("dialogue state ownership")
                if a["op"] == "if_ge":
                    writes(a["then"]); writes(a["else"])
        for node in dialog.nodes.values():
            for choice in node["choices"]: writes(choice["actions"])
        def apply(w):
            w.start(activity, tags)
            w.conversations[activity.id] = {"dialogue": dialog, "node": start, "player": player, "owner":owner, "context":dict(context or {})}
        return self._atomic(apply)

    def choices(self, activity):
        if activity not in self.activities.active: return []
        session = self.conversations[activity]
        if session["node"] is None: return []
        return session["dialogue"].available(session["node"], self.state, self.tags,
            dict(session["context"],player=session["player"],activity=activity))

    def choose(self, activity, choice):
        def apply(w):
            if activity not in w.activities.active:
                raise ValueError("inactive conversation")
            session = w.conversations[activity]
            context = dict(session["context"],player=session["player"],activity=activity)
            node, state = session["dialogue"].choose(session["node"], choice, w.state, w.tags, context,
                can_write=lambda key: w.can_write_state(key,session["owner"]))
            session["node"] = node
            w.state = state
            trace = w._process([("conversation.choice", context)])
            if node is None:
                if activity in w.activities.active:
                    w.activities.finish(activity)
                elif activity in w.activities.suspended:
                    del w.activities.suspended[activity]
                if activity in w.conversations:
                    w.tags.unregister(activity)
                    del w.conversations[activity]
            return {"next": node, "trace": trace}
        return self._atomic(apply)

    def finish(self, activity):
        def apply(w):
            ended = w.activities.suspended.pop(activity) if activity in w.activities.suspended else w.activities.finish(activity)
            w.tags.unregister(activity)
            w.conversations.pop(activity, None)
            return ended
        return self._atomic(apply)

    def resume(self, activity):
        def apply(w):
            old = w.activities.suspended[activity]
            locs = {w.positions.get(p) for p in old.participants}
            if len(locs) != 1 or None in locs:
                raise ValueError("participants not colocated")
            w.activities.resume(activity)
        return self._atomic(apply)

    def advance(self, tick, pinned=()):
        def apply(w):
            removed = w.tags.advance(tick)
            busy = {p for a in w.activities.active.values() for p in a.participants}
            if any(p not in w.characters for p in pinned): raise ValueError("unknown pinned actor")
            busy.update(pinned)
            previous = w.positions
            w.positions = assignments(w.tags, w.locations, w.characters, previous, busy, tick, w.seed)
            events = [("tag.removed", {"entity": e, "tag": t}) for e, t in removed]
            return w._process(events)
        return self._atomic(apply)

    def dispatch(self, trigger, context):
        identifier(trigger)
        # Context is trusted host input, not authored JSON.
        return self._atomic(lambda w: w._process([(trigger, dict(context))]))

    def _process(self, events):
        queue = deque(events); trace = []; work = 0; performed = set(); retired = []; script_fuel = Fuel()
        def spend(n=1):
            nonlocal work
            work += n
            if work > self.MAX_WORK: raise ValueError("world work budget")
        def enqueue(trigger, context):
            if len(trace) + len(queue) >= self.MAX_EVENTS:
                raise ValueError("event cascade budget")
            queue.append((trigger, context))
        while queue:
            if len(trace) >= self.MAX_EVENTS:
                raise ValueError("event cascade budget")
            trigger, context = queue.popleft()
            record = {"event": trigger, "context": dict(context), "rules": [], "actions": [], "interruption": None}
            trace.append(record)
            matches = []
            for owner, rule in self.rules:
                if rule["trigger"] != trigger: continue
                contexts = [context] if rule["scope"] == "context" else [
                    dict(context, nearby=c) for c in self._nearby(context.get("player"))]
                for ctx in contexts:
                    spend(256)
                    if evaluate(rule["condition"], self.tags, self.state, ctx):
                        matches.append((owner, rule, ctx))
            requests = []; request_owners = {}
            for owner, rule, ctx in matches:
                record["rules"].append(rule["id"])
                if "script" in rule:
                    self.state = run_script(rule["script"], self.state, tags=self.tags, context=ctx,
                        can_write=lambda key: self.can_write_state(key,owner), fuel=script_fuel)
                    record.setdefault("scripts", []).append(rule["id"])
                for effect in rule["effects"]:
                    spend()
                    op = effect["op"]
                    if op in ("grant_tag", "revoke_tag"):
                        entity = binding(effect["entity"], ctx)
                        if self.shared_writes:
                            allowed = entity in self.tags._entities
                        else:
                            allowed = entity in self.owners and (self.owners[entity] == owner or (owner, entity, effect["tag"]) in self.tag_permissions)
                        if not allowed:
                            continue
                        tag = effect["tag"]
                        if op == "grant_tag":
                            duration = effect["duration"]
                            changed = self.tags.grant(entity, tag, owner, None if duration is None else self.tags.now + duration)
                        else:
                            changed = self.tags.revoke(entity, tag, owner)
                        if changed:
                            enqueue("tag.added" if op == "grant_tag" else "tag.removed", dict(ctx, entity=entity, tag=tag))
                    else:
                        actor = binding(effect["actor"], ctx); target = binding(effect["target"], ctx)
                        if actor not in self.characters or target not in self._nearby(actor):
                            continue
                        if op == "action":
                            cap = effect["capability"]
                            key = (rule["id"], actor, target, cap)
                            if (not self.shared_writes and (owner, actor, cap) not in self.action_permissions) or key in performed:
                                continue
                            performed.add(key)
                            record["actions"].append({"actor": actor, "target": target, "capability": cap})
                            enqueue("action.completed", dict(ctx, actor=actor, target=target, capability=cap))
                        else:
                            activity = binding(effect["activity"], ctx)
                            old = self.activities.active.get(activity)
                            if old is None or actor in old.participants or target not in old.participants or (not self.shared_writes and (owner, actor, effect["kind"]) not in self.interruption_permissions):
                                continue
                            if len(requests) >= 128: raise ValueError("interrupt budget")
                            self.serial += 1
                            rid = "runtime.request." + str(self.serial)
                            replacement = Activity("runtime.activity." + str(self.serial), effect["kind"], (actor, target))
                            requests.append(Request(rid, actor, activity, rule["priority"], replacement, effect["policy"]))
                            request_owners[rid] = rule["id"]
            # Requests are validated against the current activity map after all effects.
            # Stable list order resolves equal priorities even for >9 requests.
            if requests:
                for request in sorted(requests, key=lambda r: -r.priority):
                    if self.activities.arbitrate([request], lambda *_: True):
                        self.tags.register(request.replacement.id)
                        if request.policy == "replace": retired.append(request.target)
                        record["interruption"] = request_owners[request.id]
                        enqueue("activity.interrupted", dict(context, actor=request.actor,
                            target=next(p for p in request.replacement.participants if p != request.actor),
                            previous_activity=request.target, activity=request.replacement.id))
                        break
        for activity in retired:
            self.tags.unregister(activity)
            self.conversations.pop(activity, None)
        return trace
