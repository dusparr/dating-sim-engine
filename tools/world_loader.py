"""Bounded JSON document includes for world content; no runtime file opcodes."""
import json
import re
from pathlib import Path, PurePosixPath
from tools.pack import Pack

NAME = re.compile(r"[A-Za-z0-9_-]+(?:/[A-Za-z0-9_-]+)*\.json")
MAX_FILE = 2 * 1024 * 1024
MAX_TOTAL = 8 * 1024 * 1024

def safe_name(path):
    if not isinstance(path, str) or len(path) > 240 or not NAME.fullmatch(path):
        raise ValueError("world document path")
    return path

def unique(pairs):
    obj = {}
    for k, v in pairs:
        if k in obj: raise ValueError("duplicate JSON key")
        obj[k] = v
    return obj

def load_definition(read, entry="world.json", groups=("locations","characters","rules")):
    """Paths are relative to the mod root, never to including documents."""
    result = {k: [] for k in groups}
    seen = set(); active = set(); total = 0
    def visit(path, depth):
        nonlocal total
        safe_name(path)
        if path in active:
            raise ValueError("cyclic world includes")
        if path in seen: return
        if depth > 12 or len(seen) + len(active) >= 64:
            raise ValueError("include budget")
        raw = read(path)
        if not isinstance(raw, bytes) or len(raw) > MAX_FILE:
            raise ValueError("document byte budget")
        total += len(raw)
        if total > MAX_TOTAL: raise ValueError("definition byte budget")
        doc = json.loads(raw, object_pairs_hook=unique)
        if not isinstance(doc, dict) or not set(doc) <= {"includes", *result}:
            raise ValueError("world document fields")
        active.add(path)
        includes = doc.get("includes", [])
        if not isinstance(includes, list) or len(includes) > 32:
            raise ValueError("include count")
        for child in includes: visit(child, depth + 1)
        for key in result:
            records = doc.get(key, [])
            if not isinstance(records, list) or len(result[key]) + len(records) > 256:
                raise ValueError("record budget")
            result[key].extend(records)
        active.remove(path); seen.add(path)
    visit(entry, 0)
    return result

def load_directory(root, entry="world.json", groups=("locations","characters","rules")):
    """For a trusted, stable local development directory."""
    root = Path(root)
    if root.is_symlink() or not root.is_dir(): raise ValueError("source directory")
    def read(name):
        path = root
        for part in PurePosixPath(name).parts:
            path = path / part
            if path.is_symlink(): raise ValueError("symlink")
        if not path.is_file(): raise ValueError("document file")
        with path.open("rb") as f: return f.read(MAX_FILE + 1)
    return load_definition(read, entry, groups)

def load_pack(pack_path, entry="world.json", prefix="", groups=("locations","characters","rules")):
    """Load from an engine-controlled immutable pack, without extraction."""
    if prefix:
        if not prefix.endswith("/") or not re.fullmatch(r"mods/[a-z0-9_.-]+/", prefix) or ".." in prefix:
            raise ValueError("profile prefix")
    with Pack(pack_path) as pack:
        if pack.kind != ("profile" if prefix else "mod"): raise ValueError("pack kind")
        def read(name):
            key = prefix + name
            if pack.entries[key][1] > MAX_FILE: raise ValueError("document byte budget")
            return pack.read(key)
        return load_definition(read, entry, groups)
