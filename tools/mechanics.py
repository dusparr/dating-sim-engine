"""Restricted data-only mechanics prototype; no external calls."""
import re
KEY=re.compile(r"[a-z][a-z0-9_.]{0,127}")
LIMIT=10**9
def integer(v):
    if type(v) is not int or abs(v)>LIMIT: raise ValueError("integer range")
    return v
def validate_actions(actions,budget=1024):
    if type(budget) is not int or not 1<=budget<=1024: raise ValueError("budget")
    count=0
    def walk(nodes,depth):
        nonlocal count
        if depth>16 or not isinstance(nodes,list): raise ValueError("nesting")
        for node in nodes:
            count+=1
            if count>budget: raise ValueError("static instruction budget")
            if not isinstance(node,dict): raise ValueError("instruction")
            op=node.get("op");key=node.get("key")
            if not isinstance(key,str) or not KEY.fullmatch(key): raise ValueError("key")
            integer(node.get("value"))
            if op in ("set","add") and set(node)=={"op","key","value"}: continue
            if op=="if_ge" and set(node)=={"op","key","value","then","else"}:
                walk(node["then"],depth+1);walk(node["else"],depth+1)
            else: raise ValueError("unsupported instruction")
    walk(actions,0)
def run_event(state,actions,budget=1024):
    validate_actions(actions,budget)
    if not isinstance(actions,list) or len(actions)>budget or len(state)>4096: raise ValueError("event budget")
    working=dict(state); remaining=budget
    for key,value in working.items():
        if not KEY.fullmatch(key): raise ValueError("state key")
        integer(value)
    def execute(nodes,depth):
        nonlocal remaining
        if depth>16 or not isinstance(nodes,list): raise ValueError("nesting")
        for node in nodes:
            remaining-=1
            if remaining<0: raise ValueError("instruction budget")
            if not isinstance(node,dict): raise ValueError("instruction")
            op=node.get("op");key=node.get("key")
            if not isinstance(key,str) or not KEY.fullmatch(key): raise ValueError("key")
            value=integer(node.get("value"))
            if op in ("set","add") and set(node)=={"op","key","value"}:
                working[key]=integer(value if op=="set" else working.get(key,0)+value)
                if len(working)>4096: raise ValueError("state budget")
            elif op=="if_ge" and set(node)=={"op","key","value","then","else"}:
                execute(node["then"] if working.get(key,0)>=value else node["else"],depth+1)
            else: raise ValueError("unsupported instruction")
    execute(actions,0)
    return working
