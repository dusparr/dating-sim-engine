"""Trusted developer parity fixtures, not a mod-facing API."""
import copy
import json
import random
import shutil
import subprocess

from tools.life_demo import ROOT, START
from tools.life_save import save, restore
from tools.local_manager import Manager, game_from_pack
from tools.safe_script import Fuel, run_script, validate_export, invoke_export
from tools.tags import Tags


def compare(actual, expected, label):
    if actual != expected:
        if isinstance(actual, dict) and isinstance(expected, dict):
            different = {k: (actual.get(k), expected.get(k)) for k in actual.keys() | expected.keys()
                         if actual.get(k) != expected.get(k)}
            raise AssertionError(f"{label}: {different}")
        raise AssertionError(f"{label}: {actual!r} != {expected!r}")


def script_parity(exe):
    tags = Tags()
    tags.register("mine.person")
    tags.grant("mine.person", "ADULT", "mine")
    cases = [
        "def gain(n):\n    return n * 2\nfor i in range(1, 4):\n    add_state('mine.x', gain(i))",
        "i = 0\nwhile True:\n    i += 1\n    if i == 3:\n        continue\n    add_state('mine.x', i)\n    if i == 5:\n        break",
        "m = {'z': 2, 'a': 3}\nm = put(m, 'm', 4)\ni = 0\nfor k in m:\n    i = i * 10 + m[k]\nset_state('mine.x', i)",
        "xs = [True, 2, 'x']\nxs = append(xs, 7)\nif 1 in xs and xs[-1] == 7 and True != 1:\n    set_state('mine.x', len(xs))",
        "if [True] == [1] and {'a': True} == {'a': 1}:\n    set_state('mine.x', 1)",
        "if -7 // 3 == -3 and 7 % -3 == -2 and -7 % 3 == 2:\n    set_state('mine.x', 1)",
        "if False and missing or True:\n    set_state('mine.x', 2)",
        "def fact(n):\n    if n == 0:\n        return 1\n    return n * fact(n - 1)\nset_state('mine.x', fact(6))",
        "if has_tag(context('partner'), 'ADULT'):\n    add_state('mine.x', 1)",
        "s = 'こんにちは😀'\nif s[-1] == '😀' and len(s) == 6:\n    set_state('mine.x', 6)",
        "x = 0\nfor i in range(4, -1, -2):\n    x += i\nset_state('mine.x', x)",
        "if 0 < 1 < 2 < 3:\n    set_state('mine.x', 3)",
        "set_state('mine.x', max(1, abs(-2), min(4, 6)))",
        "def forward(n):\n    return later(n)\ndef later(n):\n    return n+1\nset_state('mine.x', forward(4))",
        "if False:\n    pass\nelif True:\n    set_state('mine.x', 2)\nelse:\n    pass",
        "x = (\n  2 + 3\n)\nset_state('mine.x', x)",
        "s = 'é' + '\\u65e5'\nset_state('mine.x', len(s))",
        "x = {}\nx = put(x, 'a', 1)\nx = put(x, 'a', 2)\nset_state('mine.x', x['a'])",
        "x = get('mine.x')\nx //= 2\nset_state('mine.x', x)",
        "if 1: set_state('mine.x', 5)",
    ]
    rng = random.Random(892)
    # Check signed division/modulo and arithmetic precedence on deterministic random inputs.
    for _ in range(32):
        a = rng.randint(-10000, 10000)
        b = rng.choice([n for n in range(-20, 21) if n])
        cases.append(f"set_state('mine.x', ({a}) // ({b}) * 100 + ({a}) % ({b}))")
    context = {"partner": "mine.person"}
    state = {"mine.x": 4}
    for i, source in enumerate(cases):
        expected = run_script(source, state, can_write=lambda k:k.startswith("mine."), tags=tags, context=context)
        out = subprocess.run([str(exe)], input=json.dumps({"source": source, "state": state, "context": context}),
                             encoding="utf-8", capture_output=True, check=True)
        compare(json.loads(out.stdout), expected, f"script parity {i}")
    invalid = [
        "import os", "open('x')", "eval('x')", "exec('pass')", "__import__('os')",
        "if False:\n    open('x')", "x = (1).__class__", "x = [i for i in range(4)]",
        "x = f'{1}'", "x = 1.0", "x = 2 ** 3", "x = range(1, 3, step=1)",
        "x = [1][3]", "x = [[1]]", "x = {'x': 1, 'x': 2}",
        "while True:\n    pass", "def f():\n    return f()\nf()",
        "x = 1000000000 * 1000000000", "x = 1 // 0", "x = 1 % 0",
        "x = range(257)", "x = range(0, 2, 0)", "return 1", "break",
        "len = 2", "def len():\n    pass", "set_state('host.x', 1)",
        "set_state('mine.x', 4)\nwhile True:\n    pass",
        "x = 'a' * 1000000000", "x = missing", "x = 1 in {}", "x = False not in {}",
    ]
    for i, source in enumerate(invalid):
        try:
            run_script(source, state, can_write=lambda k:k.startswith("mine."), tags=tags, context=context)
        except ValueError:
            pass
        else:
            raise AssertionError(f"Python accepted invalid script {i}")
        out = subprocess.run([str(exe)], input=json.dumps({"source": source, "state": state}),
                             encoding="utf-8", capture_output=True)
        compare(out.returncode, 1, f"native rejection {i}")
    pure = [
        ("def exported(n):\n    return n * 3", [4]),
        ("def exported(n):\n    return put({'a': n}, 'b', n + 1)", [2]),
        ("def exported(n):\n    return append(n, 5)", [[1, 2]]),
    ]
    for source, args in pure:
        converted = [tuple(v) if isinstance(v, list) else v for v in args]
        expected = invoke_export(validate_export(source), converted, Fuel(), 0)
        # Python tuples and the native list both serialize to JSON arrays.
        expected = json.loads(json.dumps(expected))
        out = subprocess.run([str(exe)], input=json.dumps({"source": source, "pure_args": args}),
                             encoding="utf-8", capture_output=True, check=True)
        compare(json.loads(out.stdout), expected, "pure export")
    print(f"{len(cases)} script parity cases, {len(invalid)} paired rejection cases, {len(pure)} pure exports passed", flush=True)


def snapshot(g):
    s = None
    if g.session:
        raw = g.session
        dialogue = g.world.conversations.get(raw["id"])
        s = dict(id=raw["id"], activity=raw["activity"], partner=raw["partner"],
                 node=dialogue["node"] if dialogue else None, booking=raw["booking"],
                 draws=raw.get("draws", 0))
        if "mini" in raw:
            s["mini"] = copy.deepcopy(raw["mini"])
    return copy.deepcopy(dict(
        tick=g.tick, player=g.player, location=g.location, positions=g.world.positions,
        state=g.world.state, stats=[[*k,v] for k,v in sorted(g.values.items())],
        relationships=[[*k,v] for k,v in sorted(g.relations.items())],
        items=[[*k,v] for k,v in sorted(g.items.items())], calendar=g.calendar(),
        session=s, choices=[c["id"] for c in g.choices()], dialogue=g.dialogue_text(),
        active=sorted(g.world.activities.active), suspended=sorted(g.world.activities.suspended),
        last_minigame=g.last_minigame, trace=g.last_trace))


def game_parity(exe, profile, tmp):
    P = "sample.people."
    S = "sample.social."
    T = "sample.town."
    def travel(route):
        return dict(op="travel", route=T+route)
    def start(activity):
        return dict(op="start", activity=S+activity, partner=P+"alma")
    def choose(choice):
        return dict(op="choose", choice=choice)
    trip = travel("station_campus")
    chat = [trip, start("chat"), choose("kind"), choose("leave")]
    date = chat + [
        dict(op="book", activity=S+"coffee", partner=P+"alma", location=T+"cafe", tick=735),
        travel("campus_cafe"), dict(op="wait", minutes=215), start("coffee"), choose("sweet")]
    rings = [trip, start("play_rings"), *[choose("steady")]*3, start("gift_token")]
    loop = [trip, start("chat"), choose("kind"), choose("back"), choose("kind"), choose("leave")]
    bold = [trip, start("play_rings"), choose("bold"), choose("bold"), choose("bold")]
    quit_game = [trip, start("play_rings"), choose("end")]
    scenarios = [(profile, date, 0), (profile, rings, 0), (profile, loop, 4),
                 (profile, quit_game, 0), (profile, [dict(op="wait",minutes=5*1440)], 0)]
    # Use deterministic seeds, stopping the authored minigame after its actual final round.
    for seed in range(4):
        g = game_from_pack(profile, START, seed)
        commands = []
        for c in bold:
            if c["op"] == "choose" and g.session is None:
                break
            g.command(c["op"], **{k:v for k,v in c.items() if k!="op"})
            commands.append(c)
        scenarios.append((profile, commands, seed))
    # Actual separately packaged cross-mod reaction; student character from another
    # pack is located in a SCHOOL, intervenes and suspends the conversation.
    src = tmp/"native-reactive"
    shutil.copytree(ROOT, src)
    people = src/"people"/"world.json"
    data = json.loads(people.read_text(encoding="utf-8"))
    bea = next(c for c in data["characters"] if c["id"]==P+"bea")
    bea["tags"].append("ANGRY")
    bea["schedule"][0]["selector"] = {"all_tags":["SCHOOL"]}
    data["rules"].append({
        "id":P+"react", "trigger":"conversation.choice", "priority":10,"scope":"nearby",
        "condition":{"op":"tags","entity":"$nearby","all_tags":["ANGRY"]},
        "script":"add_state('sample.social.reactions', 1)",
        "effects":[
            {"op":"action","actor":"$nearby","target":"$player","capability":"slap"},
            {"op":"interrupt","actor":"$nearby","target":"$player","activity":"$activity","kind":"argument","policy":"suspend"}]})
    people.write_text(json.dumps(data), encoding="utf-8")
    manager = Manager(tmp/"native-reactive-cache")
    for mod in ("people","town","social"):
        manager.install_directory(src/mod)
    manager.activate({S[:-1]:"*"}, START)
    scenarios.append((manager.active()[0], [trip,start("chat"),choose("kind"),dict(op="resolve"),
                                           choose("back"),dict(op="resolve"), choose("kind"),
                                           dict(op="resolve"), choose("leave"),dict(op="resolve")],0))
    # Failed write at the end of an activity must not pass native validation/execution.
    # Full command rollback is separately asserted inside native_game_test.
    total = 0
    save_count = 0
    for i, (p, commands, seed) in enumerate(scenarios):
        g = game_from_pack(p, START, seed)
        expected = [snapshot(g)]
        for command in commands:
            g.command(command["op"], **{k:v for k,v in command.items() if k!="op"})
            expected.append(snapshot(g))
        r = subprocess.run([str(exe),str(p),START,str(seed)], input=json.dumps(commands),
                           encoding="utf-8",capture_output=True)
        if r.returncode:
            raise AssertionError(f"native replay {i} rejected: {r.stderr}")
        actual = [json.loads(line) for line in r.stdout.splitlines()]
        compare(len(actual),len(expected),f"game replay count {i}")
        for step,(a,e) in enumerate(zip(actual,expected)):
            compare(a,e,f"game replay {i} step {step}")
        total += len(expected)
        # Both runtimes produce the original Python v2 schema, including the same
        # canonical content hash and actual package fingerprint.
        file = tmp/f"native-save-{i}.json"
        save(g,file)
        raw = file.read_text(encoding="utf-8")
        native = subprocess.run([str(exe),str(p),"--restore"],input=raw,encoding="utf-8",capture_output=True,check=True)
        compare(json.loads(native.stdout),expected[-1],f"Python save -> native {i}")
        native = subprocess.run([str(exe),str(p),START,str(seed),"--save"], input=json.dumps(commands),
                                encoding="utf-8",capture_output=True,check=True)
        compare(json.loads(native.stdout),json.loads(raw),f"native/Python save document {i}")
        file.write_text(native.stdout, encoding="utf-8")
        restored = restore(file,lambda start,seed:game_from_pack(p,start,seed))
        compare(snapshot(restored), expected[-1], f"native save -> Python {i}")
        save_count += 2
        if i==0:
            tampered = json.loads(raw)
            tampered["fingerprint"] = "0"*64
            invalid = [tampered, dict(json.loads(raw),journal=[{"op":"__dict__","args":{}}]),
                       dict(json.loads(raw),vault_initial={})]
            for bad in invalid:
                result = subprocess.run([str(exe),str(p),"--restore"],input=json.dumps(bad),encoding="utf-8",capture_output=True)
                compare(result.returncode,1,"invalid save rejection")
    print(f"{len(scenarios)} full gameplay replays; {total} complete state/trace snapshots matched Python", flush=True)
    print(f"{save_count} bidirectional v2 save restores and 3 tampered/unauthorized save rejections passed", flush=True)
