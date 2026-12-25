"""Validate authored JSON action files without running them."""
import argparse,json
from tools.mechanics import validate_actions
def load_actions(path):
    with open(path,"rb") as f: raw=f.read(1024*1024+1)
    if len(raw)>1024*1024: raise ValueError("script byte budget")
    def unique(pairs):
        obj={}
        for k,v in pairs:
            if k in obj: raise ValueError("duplicate JSON key")
            obj[k]=v
        return obj
    actions=json.loads(raw,object_pairs_hook=unique)
    validate_actions(actions)
    return actions
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("script");a=p.parse_args()
    load_actions(a.script)
    print("Valid prototype action array")
