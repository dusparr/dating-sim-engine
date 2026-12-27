"""Validate local source folders/.dsmod packages using the trusted native engine.

No downloads or changes to the player's library. All compilation is temporary.
The executable is selected by the developer, never by a mod.
"""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile


def check_profile(engine, sources, roots=None, start=None, seed=0):
    engine = Path(engine).resolve(strict=True)
    if not engine.is_file():
        raise ValueError("native engine must be an existing executable")
    if not 1 <= len(sources) <= 128:
        raise ValueError("provide 1–128 source folders or packages")
    installed = []
    with tempfile.TemporaryDirectory(prefix="dating-author-") as temporary:
        library = Path(temporary)/"library"
        def call(command, *args, payload=None):
            result = subprocess.run([str(engine), str(library), command, *map(str,args)],
                input=json.dumps(payload) if payload is not None else "", encoding="utf-8",
                capture_output=True, timeout=120, check=False)
            if result.returncode:
                raise ValueError(result.stderr.strip()[:1024] or f"native exit {result.returncode}")
            return json.loads(result.stdout)
        for source in sources:
            try:
                source = Path(source).absolute()
                installed.append(call("pack-install" if source.is_dir() else "install", source))
            except (ValueError,OSError,subprocess.SubprocessError) as exc:
                return {"ok":False,"phase":"source install","source":str(source),"error":str(exc),"installed":installed}
        request = {"roots": roots if roots is not None else {p["id"]:"*" for p in installed}, "seed":seed}
        if start is not None:
            request["start"]=start
        try:
            report=call("preview",payload=request)
        except (ValueError,OSError,subprocess.SubprocessError) as exc:
            report={"ok":False,"phase":"native preview","error":str(exc)}
        report["installed"]=installed
        return report


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine",required=True,type=Path)
    parser.add_argument("--root",action="append",default=[],metavar="MOD=CONSTRAINT")
    parser.add_argument("--start")
    parser.add_argument("--seed",type=int,default=0)
    parser.add_argument("sources",nargs="+",type=Path)
    args=parser.parse_args()
    roots={}
    for root in args.root:
        key,sep,value=root.partition("=")
        if not sep or not key or not value or key in roots:
            parser.error("unique --root MOD=CONSTRAINT required")
        roots[key]=value
    try:
        report=check_profile(args.engine,args.sources,roots or None,args.start,args.seed)
    except (ValueError,OSError,subprocess.SubprocessError) as exc:
        report={"ok":False,"phase":"setup","error":str(exc)}
    print(json.dumps(report,ensure_ascii=True,indent=2))
    return 0 if report["ok"] else 1


if __name__=="__main__":
    raise SystemExit(main())
