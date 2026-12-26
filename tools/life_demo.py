"""Install and activate the bundled original reference game."""
from pathlib import Path
from tools.local_manager import Manager
ROOT=Path(__file__).resolve().parents[1]/"examples/life"
START="sample.people.harbor"
def reference(manager):
    for mod in ("town","people","social"):manager.install_directory(ROOT/mod)
    return manager.activate({"sample.social":"*"},START)
if __name__=="__main__":
    import argparse,json,tempfile
    p=argparse.ArgumentParser();p.add_argument("--minigame",action="store_true");args=p.parse_args()
    with tempfile.TemporaryDirectory() as d:
        game=reference(Manager(d))
        game.command("travel",route="sample.town.station_campus")
        if args.minigame:
            partner="sample.people.alma";item="sample.social.practice_token"
            game.command("start",activity="sample.social.play_rings",partner=partner)
            for _ in range(3):game.command("choose",choice="steady")
            earned=game.item_count(game.player,item)
            game.command("start",activity="sample.social.gift_token",partner=partner)
            print(json.dumps({"minigame":game.last_minigame,"earned":earned,
                "player_tokens":game.item_count(game.player,item),"partner_tokens":game.item_count(partner,item),
                "affection":game.relation(partner,game.player,"sample.social.affection"),"tick":game.tick},indent=2))
            raise SystemExit(0)
        game.command("start",activity="sample.social.chat",partner="sample.people.alma")
        game.command("choose",choice="kind");game.command("choose",choice="leave")
        game.command("book",activity="sample.social.coffee",partner="sample.people.alma",location="sample.town.cafe",tick=735)
        game.command("travel",route="sample.town.campus_cafe");game.command("wait",minutes=215)
        game.command("start",activity="sample.social.coffee",partner="sample.people.alma")
        game.command("choose",choice="sweet")
        print(json.dumps({"location":game.name(game.location),"tick":game.tick,
            "affection":game.relation("sample.people.alma",game.player,"sample.social.affection"),
            "money":game.stat(game.player,"sample.social.money"),"appointments":game.calendar()},indent=2))
