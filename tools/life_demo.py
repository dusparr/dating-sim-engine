"""Install and activate the bundled original reference game."""
from pathlib import Path
from tools.local_manager import Manager
ROOT=Path(__file__).resolve().parents[1]/"examples/life"
START="sample.people.harbor"
def reference(manager):
    for mod in ("town","people","social"):manager.install_directory(ROOT/mod)
    return manager.activate({"sample.social":"*"},START)
if __name__=="__main__":
    import tempfile
    with tempfile.TemporaryDirectory() as d:
        game=reference(Manager(d))
        game.command("travel",route="sample.town.station_campus")
        game.command("start",activity="sample.social.chat",partner="sample.people.alma")
        game.command("choose",choice="kind");game.command("choose",choice="leave")
        game.command("book",activity="sample.social.coffee",partner="sample.people.alma",location="sample.town.cafe",tick=735)
        game.command("travel",route="sample.town.campus_cafe");game.command("wait",minutes=215)
        game.command("start",activity="sample.social.coffee",partner="sample.people.alma")
        game.command("choose",choice="sweet")
        import json
        print(json.dumps({"location":game.name(game.location),"tick":game.tick,
            "affection":game.relation("sample.people.alma",game.player,"sample.social.affection"),
            "money":game.stat(game.player,"sample.social.money"),"appointments":game.calendar()},indent=2))
