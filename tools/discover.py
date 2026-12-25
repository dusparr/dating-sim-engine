"""Development-only GitHub catalog lookup; no package downloads or execution."""
import argparse
import collections
import json
import re
import sqlite3
import urllib.request
import urllib.parse

MAX_BYTES = 2 * 1024 * 1024
REPO = re.compile(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+")
PATH = re.compile(r"[A-Za-z0-9_.-]+(?:/[A-Za-z0-9_.-]+)*")
class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        raise ValueError("redirect refused")
def get(url):
    opener = urllib.request.build_opener(NoRedirect())
    with opener.open(urllib.request.Request(url, headers={"User-Agent":"DatingSimRegistryDev","Accept":"application/json"}), timeout=10) as response:
        data = response.read(MAX_BYTES + 1)
    if len(data) > MAX_BYTES:
        raise ValueError("response too large")
    return json.loads(data)
def discover(root, db, fetch=get, limit=256):
    pending = collections.deque([(root, "catalog.json", 0)])
    aliases = {}
    seen = set()
    edges = []
    errors = []
    requests = 0
    db.execute("CREATE TABLE IF NOT EXISTS discovered_catalogs(repo_id TEXT, sha TEXT, path TEXT, name TEXT, PRIMARY KEY(repo_id,sha,path))")
    while pending and len(seen) < limit and requests < limit * 3:
        repo, path, depth = pending.popleft()
        if depth > 16 or not REPO.fullmatch(repo) or not PATH.fullmatch(path) or any(p in (".","..") for p in path.split("/")+repo.split("/")):
            continue
        alias = (repo.lower(), path)
        if alias in aliases:
            continue
        aliases[alias] = None
        try:
            requests += 1
            meta = fetch("https://api.github.com/repos/" + repo)
            canonical = meta["full_name"]
            if not REPO.fullmatch(canonical):
                raise ValueError("invalid canonical name")
            requests += 1
            commit = fetch("https://api.github.com/repos/" + canonical + "/commits/" + urllib.parse.quote(meta["default_branch"], safe=""))
            sha = commit["sha"]
            if not re.fullmatch(r"[a-f0-9]{40}", sha):
                raise ValueError("invalid commit")
            key = (str(meta["id"]), sha, path)
            aliases[alias] = key
            if key in seen:
                continue
            requests += 1
            catalog = fetch("https://raw.githubusercontent.com/" + canonical + "/" + sha + "/" + path)
            if catalog["schema_version"] != 1 or not isinstance(catalog["name"], str) or len(catalog["name"]) > 200:
                raise ValueError("invalid catalog")
            children = catalog["sources"]
            if not isinstance(children, list) or len(children) > 256:
                raise ValueError("invalid sources")
            seen.add(key)
            db.execute("INSERT OR REPLACE INTO discovered_catalogs VALUES (?,?,?,?)", (*key,catalog["name"]))
            for child in children:
                if isinstance(child, dict) and child.get("type") == "catalog" and isinstance(child.get("repository"),str) and isinstance(child.get("path"),str):
                    pending.append((child["repository"],child["path"],depth+1))
        except (OSError, ValueError, KeyError, TypeError) as exc:
            errors.append((repo,path,str(exc)))
    db.commit()
    return {"catalogs":len(seen),"requests":requests,"errors":errors,"truncated":bool(pending)}
if __name__ == "__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("repository")
    parser.add_argument("--db",default="registry.sqlite")
    args=parser.parse_args()
    with sqlite3.connect(args.db) as db:
        result=discover(args.repository,db)
    print(json.dumps(result,indent=2))
