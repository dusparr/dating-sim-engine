"""Restricted Python-shaped DSL. Parse syntax only; never compile/evaluate Python code.

All values are bounded primitives or flat, script-immutable collections; all calls are
explicit interpreter dispatches. The trusted host supplies state permissions.
"""
import ast
import re
from tools.mechanics import integer, KEY
from tools.tags import identifier, tag_name

MAX_SOURCE = 16384
MAX_NODES = 1024
MAX_DEPTH = 32
MAX_STEPS = 8192
MAX_CALL_DEPTH = 16
MAX_LIST = 256
MAX_STRING = 1024
MAX_LOCALS = 64
NAME = re.compile(r"[a-zA-Z][a-zA-Z0-9_]{0,63}")
PURE_BUILTINS = frozenset(("range", "len", "abs", "min", "max", "append", "put"))
BUILTINS = PURE_BUILTINS | {"get", "set_state", "add_state", "has_tag", "context"}
LIFE_BUILTINS = frozenset(("get_stat", "set_stat", "add_stat", "get_relation", "set_relation",
    "add_relation", "item_count", "add_item", "transfer_item", "inventory", "characters_at",
    "find_characters", "location_of", "game_tick", "call_export", "random_int",
    "game_get", "game_set", "game_finish", "vault_enabled", "vault_read", "vault_write", "vault_delete"))
BINOPS = (ast.Add, ast.Sub, ast.Mult, ast.FloorDiv, ast.Mod)
CMPOPS = (ast.Eq, ast.NotEq, ast.Lt, ast.LtE, ast.Gt, ast.GtE, ast.In, ast.NotIn)


class ScriptError(ValueError):
    pass


def name(s):
    if not NAME.fullmatch(s) or "__" in s:
        raise ScriptError("invalid script name")
    return s


def atom(x):
    if type(x) is bool:
        return x
    if type(x) is int:
        return integer(x)
    if type(x) is str and len(x) <= MAX_STRING:
        return x
    raise ScriptError("unsupported script value")


def scalar_int(x):
    if type(x) is not int:
        raise ScriptError("expected integer")
    return integer(x)


def key(x):
    if type(x) is not str or not KEY.fullmatch(x):
        raise ScriptError("invalid state key")
    return x


class Program:
    def __init__(self, source, allowed=BUILTINS):
        self.allowed = frozenset(allowed)
        if not self.allowed <= BUILTINS | LIFE_BUILTINS: raise ScriptError("unknown capability")
        if type(source) is not str or len(source) > MAX_SOURCE:
            raise ScriptError("script source budget")
        try:
            if len(source.encode("utf-8")) > MAX_SOURCE:
                raise ScriptError("script source budget")
            tree = ast.parse(source, mode="exec")
        except (SyntaxError, RecursionError, UnicodeError, OverflowError) as e:
            raise ScriptError("invalid script syntax") from e
        count = 0
        stack = [(tree, 0)]
        while stack:
            n, depth = stack.pop()
            count += 1
            if count > MAX_NODES or depth > MAX_DEPTH:
                raise ScriptError("script syntax budget")
            stack.extend((child, depth + 1) for child in ast.iter_child_nodes(n))
        self.functions = {}
        for n in tree.body:
            if type(n) is ast.FunctionDef:
                f = name(n.name)
                a = n.args
                if (f in BUILTINS | LIFE_BUILTINS or f in self.functions or n.decorator_list or
                    n.returns is not None or n.type_comment or getattr(n, "type_params", ()) or
                    a.posonlyargs or a.kwonlyargs or a.vararg or a.kwarg or a.defaults or
                    a.kw_defaults or len(a.args) > 8 or any(x.annotation for x in a.args)):
                    raise ScriptError("unsupported function definition")
                args = [name(x.arg) for x in a.args]
                if len(set(args)) != len(args):
                    raise ScriptError("duplicate parameter")
                self.functions[f] = (args, n.body)
        self.reserved = BUILTINS | LIFE_BUILTINS | self.functions.keys()
        self.callable = self.allowed | self.functions.keys()
        for args, body in self.functions.values():
            if any(a in self.reserved for a in args):
                raise ScriptError("reserved parameter name")
            self.check_block(body, True, False)
        self.body = [n for n in tree.body if type(n) is not ast.FunctionDef]
        self.check_block(self.body, False, False)

    def target(self, node):
        if type(node) is not ast.Name or name(node.id) in self.reserved:
            raise ScriptError("assignment requires a local name")
        return node.id

    def check_block(self, body, in_function, in_loop):
        for n in body:
            t = type(n)
            if t is ast.Assign and len(n.targets) == 1:
                self.target(n.targets[0]); self.check_expr(n.value)
            elif t is ast.AugAssign and type(n.op) in BINOPS:
                self.target(n.target); self.check_expr(n.value)
            elif t is ast.Expr:
                self.check_expr(n.value)
            elif t is ast.If:
                self.check_expr(n.test)
                self.check_block(n.body, in_function, in_loop)
                self.check_block(n.orelse, in_function, in_loop)
            elif t in (ast.For, ast.While) and not n.orelse:
                if t is ast.For:
                    self.target(n.target); self.check_expr(n.iter)
                else:
                    self.check_expr(n.test)
                self.check_block(n.body, in_function, True)
            elif t in (ast.Break, ast.Continue) and in_loop:
                pass
            elif t is ast.Return and in_function:
                if n.value is not None:
                    self.check_expr(n.value)
            elif t is ast.Pass:
                pass
            else:
                raise ScriptError("unsupported script statement: " + t.__name__)

    def check_expr(self, n):
        t = type(n)
        if t is ast.Constant:
            atom(n.value)
        elif t is ast.Name:
            name(n.id)
            if n.id in self.reserved:
                raise ScriptError("functions are not values")
        elif t is ast.List and len(n.elts) <= MAX_LIST:
            for item in n.elts:
                self.check_expr(item)
        elif t is ast.Dict and len(n.keys) <= MAX_LIST:
            for k, v in zip(n.keys, n.values):
                if k is None: raise ScriptError("map unpacking unsupported")
                self.check_expr(k); self.check_expr(v)
        elif t is ast.BinOp and type(n.op) in BINOPS:
            self.check_expr(n.left); self.check_expr(n.right)
        elif t is ast.UnaryOp and type(n.op) in (ast.Not, ast.USub, ast.UAdd):
            self.check_expr(n.operand)
        elif t is ast.BoolOp and type(n.op) in (ast.And, ast.Or):
            for value in n.values:
                self.check_expr(value)
        elif t is ast.Compare and all(type(op) in CMPOPS for op in n.ops):
            self.check_expr(n.left)
            for value in n.comparators:
                self.check_expr(value)
        elif t is ast.Subscript:
            self.check_expr(n.value); self.check_expr(n.slice)
        elif t is ast.Call and type(n.func) is ast.Name and not n.keywords:
            if n.func.id not in self.callable or len(n.args) > 8:
                raise ScriptError("unknown function or argument budget")
            for arg in n.args:
                self.check_expr(arg)
        else:
            raise ScriptError("unsupported script expression: " + t.__name__)


class Fuel:
    def __init__(self, steps=MAX_STEPS):
        if type(steps) is not int or not 1 <= steps <= MAX_STEPS:
            raise ScriptError("script execution budget")
        self.remaining = steps

    def spend(self, n=1):
        self.remaining -= n
        if self.remaining < 0:
            raise ScriptError("script execution budget exhausted")


class _Return(Exception):
    def __init__(self, value):
        self.value = value


class _Break(Exception):
    pass


class _Continue(Exception):
    pass


class Machine:
    def __init__(self, program, state, can_write, tags, context, fuel, capabilities=None, depth=0):
        if not isinstance(state, dict) or len(state) > 4096:
            raise ScriptError("state budget")
        self.state = {key(k): integer(v) for k, v in state.items()}
        self.p = program
        self.can_write = can_write
        self.tags = tags
        self.context = context or {}
        self.fuel = fuel
        self.depth = depth
        self.capabilities = capabilities or {}

    def put(self, env, k, v):
        if k not in env and len(env) >= MAX_LOCALS:
            raise ScriptError("local variable budget")
        env[k] = v

    def read(self, env, k):
        if k not in env:
            raise ScriptError("undefined local: " + k)
        return env[k]

    def binary(self, op, a, b):
        if type(op) is ast.Add and type(a) is str and type(b) is str:
            return atom(a + b)
        a, b = scalar_int(a), scalar_int(b)
        if type(op) is ast.Add: value = a + b
        elif type(op) is ast.Sub: value = a - b
        elif type(op) is ast.Mult: value = a * b
        elif type(op) in (ast.FloorDiv, ast.Mod):
            if b == 0:
                raise ScriptError("division by zero")
            value = a // b if type(op) is ast.FloorDiv else a % b
        else:
            raise ScriptError("unsupported arithmetic")
        return integer(value)

    def compare(self, op, a, b):
        self.fuel.spend(max(len(a) if type(a) in (tuple, str, dict) else 1,
                            len(b) if type(b) in (tuple, str, dict) else 1))
        if type(op) in (ast.In, ast.NotIn):
            if type(b) not in (tuple, str, dict) or type(a) not in (bool, int, str) or (type(b) in (str, dict) and type(a) is not str):
                raise ScriptError("invalid membership")
            present = a in b
            return present if type(op) is ast.In else not present
        if type(op) is ast.Eq: return type(a) is type(b) and a == b
        if type(op) is ast.NotEq: return not (type(a) is type(b) and a == b)
        if type(a) is not type(b) or type(a) not in (int, str):
            raise ScriptError("incompatible comparison")
        if type(op) is ast.Lt: return a < b
        if type(op) is ast.LtE: return a <= b
        if type(op) is ast.Gt: return a > b
        if type(op) is ast.GtE: return a >= b
        raise ScriptError("comparison")

    def expression(self, n, env):
        self.fuel.spend()
        t = type(n)
        if t is ast.Constant: return atom(n.value)
        if t is ast.Name: return self.read(env, n.id)
        if t is ast.List:
            return tuple(atom(self.expression(e, env)) for e in n.elts)
        if t is ast.Dict:
            result = {}
            for k, v in zip(n.keys, n.values):
                idx = self.expression(k, env)
                if type(idx) is not str or idx in result:
                    raise ScriptError("map keys must be unique strings")
                result[idx] = atom(self.expression(v, env))
            return result
        if t is ast.BinOp:
            return self.binary(n.op, self.expression(n.left, env), self.expression(n.right, env))
        if t is ast.UnaryOp:
            v = self.expression(n.operand, env)
            if type(n.op) is ast.Not: return not v
            return integer(-scalar_int(v) if type(n.op) is ast.USub else scalar_int(v))
        if t is ast.BoolOp:
            for e in n.values:
                v = self.expression(e, env)
                if type(n.op) is ast.And and not v: return v
                if type(n.op) is ast.Or and v: return v
            return v
        if t is ast.Compare:
            a = self.expression(n.left, env)
            for op, e in zip(n.ops, n.comparators):
                b = self.expression(e, env)
                if not self.compare(op, a, b): return False
                a = b
            return True
        if t is ast.Subscript:
            v = self.expression(n.value, env); i = self.expression(n.slice, env)
            if type(v) is dict:
                if type(i) is not str or i not in v: raise ScriptError("invalid map index")
                return v[i]
            i = scalar_int(i)
            if type(v) not in (tuple, str) or not -len(v) <= i < len(v):
                raise ScriptError("invalid sequence index")
            return v[i]
        if t is ast.Call:
            return self.call(n.func.id, [self.expression(a, env) for a in n.args])
        raise ScriptError("expression")

    def call(self, f, args):
        self.fuel.spend()
        if f in self.p.functions:
            params, body = self.p.functions[f]
            if len(params) != len(args) or self.depth >= MAX_CALL_DEPTH:
                raise ScriptError("function arity or call depth")
            self.depth += 1
            try:
                self.block(body, dict(zip(params, args)))
            except _Return as r:
                return r.value
            finally:
                self.depth -= 1
            return False
        if f in self.capabilities:
            # Only trusted host code installs these callbacks. No host object can cross the DSL boundary.
            try: return data_value(self.capabilities[f](self, *args))
            except TypeError as e: raise ScriptError("invalid capability arguments: "+f) from e
        if f == "range" and 1 <= len(args) <= 3:
            try: r = range(*(scalar_int(x) for x in args))
            except ValueError as e: raise ScriptError("invalid range") from e
            if len(r) > MAX_LIST: raise ScriptError("range budget")
            self.fuel.spend(len(r))
            return tuple(r)
        if f == "len" and len(args) == 1 and type(args[0]) in (tuple, str, dict):
            return len(args[0])
        if f == "append" and len(args) == 2 and type(args[0]) is tuple:
            if len(args[0]) >= MAX_LIST: raise ScriptError("list budget")
            self.fuel.spend(len(args[0]) + 1)
            return args[0] + (atom(args[1]),)
        if f == "put" and len(args) == 3 and type(args[0]) is dict and type(args[1]) is str:
            if len(args[0]) >= MAX_LIST and args[1] not in args[0]: raise ScriptError("map budget")
            self.fuel.spend(len(args[0]) + 1)
            return dict(args[0], **{args[1]: atom(args[2])})
        if f == "abs" and len(args) == 1:
            return integer(abs(scalar_int(args[0])))
        if f in ("min", "max") and args:
            nums = tuple(scalar_int(x) for x in args)
            return min(nums) if f == "min" else max(nums)
        if f == "get" and len(args) == 1:
            return self.state.get(key(args[0]), 0)
        if f in ("set_state", "add_state") and len(args) == 2:
            k, v = key(args[0]), scalar_int(args[1])
            if self.can_write is None or not self.can_write(k):
                raise ScriptError("state write denied: " + k)
            if f == "add_state": v = integer(self.state.get(k, 0) + v)
            if k not in self.state and len(self.state) >= 4096:
                raise ScriptError("state budget")
            self.state[k] = v
            return v
        if f == "context" and len(args) == 1 and type(args[0]) is str:
            name(args[0])
            if args[0] not in self.context: raise ScriptError("missing context")
            return atom(self.context[args[0]])
        if f == "has_tag" and len(args) == 2 and self.tags is not None:
            identifier(args[0]); tag_name(args[1])
            return self.tags.matches(args[0], all_tags=[args[1]])
        raise ScriptError("invalid builtin call: " + f)

    def loop_body(self, body, env):
        self.fuel.spend()
        try:
            self.block(body, env)
        except _Continue:
            pass
        except _Break:
            return False
        return True

    def block(self, body, env):
        for n in body:
            self.fuel.spend()
            t = type(n)
            if t is ast.Assign:
                self.put(env, n.targets[0].id, self.expression(n.value, env))
            elif t is ast.AugAssign:
                self.put(env, n.target.id, self.binary(n.op, self.read(env, n.target.id), self.expression(n.value, env)))
            elif t is ast.Expr:
                self.expression(n.value, env)
            elif t is ast.If:
                self.block(n.body if self.expression(n.test, env) else n.orelse, env)
            elif t is ast.For:
                seq = self.expression(n.iter, env)
                if type(seq) not in (tuple, str, dict): raise ScriptError("for requires a sequence")
                for v in seq:
                    self.put(env, n.target.id, v)
                    if not self.loop_body(n.body, env): break
            elif t is ast.While:
                while self.expression(n.test, env):
                    if not self.loop_body(n.body, env): break
            elif t is ast.Return:
                raise _Return(False if n.value is None else self.expression(n.value, env))
            elif t is ast.Break: raise _Break()
            elif t is ast.Continue: raise _Continue()
            elif t is not ast.Pass: raise ScriptError("statement")


def data_value(x):
    if type(x) is tuple and len(x) <= MAX_LIST:
        return tuple(atom(v) for v in x)
    if type(x) is dict and len(x) <= MAX_LIST:
        if any(type(k) is not str for k in x): raise ScriptError("map key")
        return {atom(k):atom(v) for k,v in x.items()}
    return atom(x)

def validate_script(source, *, life=False):
    Program(source, BUILTINS | LIFE_BUILTINS if life else BUILTINS)

def validate_export(source):
    program = Program(source, PURE_BUILTINS)
    if program.body or "exported" not in program.functions: raise ScriptError("export must define exported and only functions")
    return program

def invoke_export(program, args, fuel, depth):
    # Pure by construction: no game state, host callbacks, context, or recursive cross-mod imports.
    machine = Machine(program, {}, None, None, None, fuel, depth=depth)
    return data_value(machine.call("exported", [data_value(a) for a in args]))


def run_script(source, state, *, can_write=None, tags=None, context=None, fuel=None, capabilities=None):
    """Transactional: returns a new integer-state dict; input is never mutated."""
    capabilities = capabilities or {}
    if set(capabilities) - LIFE_BUILTINS: raise ScriptError("unknown host capability")
    machine = Machine(Program(source, BUILTINS | capabilities.keys()), state, can_write, tags, context, fuel or Fuel(),capabilities)
    try:
        machine.block(machine.p.body, {})
    except (ZeroDivisionError, OverflowError, RecursionError) as e:
        raise ScriptError("script runtime limit") from e
    return machine.state
