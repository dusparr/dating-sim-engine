"""Run the original-character cross-mod fixture without network or runners."""
import json
from pathlib import Path
from tools.world import World
from tools.activities import Activity
from tools.world_loader import load_directory

def make_world():
    root = Path(__file__).resolve().parents[1] / "docs/scripting/examples/world"
    defs = {name: load_directory(root, name + ".json") for name in ("city", "people", "social")}
    return World(defs, seed=1,
                 tag_permissions=[("social", "people.bea", "ANGRY")],
                 action_permissions=[("social", "people.bea", "social.slap")],
                 interruption_permissions=[("social", "people.bea", "confrontation")])

def demo():
    world = make_world()
    world.advance(480)
    world.start(Activity("talk", "conversation", ("people.player", "people.alma")), ["FLIRTING"])
    trace = world.dispatch("conversation.choice", {"player": "people.player", "activity": "talk"})
    return {"positions": world.positions, "trace": trace, "suspended": sorted(world.activities.suspended)}
if __name__ == "__main__":
    print(json.dumps(demo(), indent=2))
