# Local prototype verification

Source-only development, no GitHub Actions, runners or uploaded artifacts.

The 29 existing Python tests were fetched from the previous main commit and passed in a local scratch checkout. After integrating the world runtime, the complete fetched Python suite passed 44 tests. This includes cross-mod tag/placement chains, permissions, event budget rollback, timed tags, dialogue cursor preservation, capacity, busy participant behavior, include cycle/path safety, and identical world event traces when loading loose definitions or the packed profile. The four world example JSON documents also passed Draft 2020-12 schema validation using local references.

Commands: `PYTHONDONTWRITEBYTECODE=1 python -m unittest discover -s tests -v`, `PYTHONDONTWRITEBYTECODE=1 python -m tools.world_demo`. Temporary binary fixtures generated within tests are discarded. C++ build, live GitHub provider requests and production security/performance remain unverified.

## Life prototype and Safe Script batch

Ran the full fetched local Python regression suite: 74 tests passed, including 15 life-session tests, 15 Safe Script tests, and the existing 44 tests. Coverage includes directed relationships and derived tags, scheduling, timed travel, appointment eligibility and completion, atomic local activation, save replay, packed dialogue loops and script persistence, condition-based loop exit, script-driven world rules, state ownership, forbidden syntax, loop/function/range/value limits, and transaction rollback. Twelve world/life example JSON documents passed Draft 2020-12 schema validation with local references. The headless demo completed the booked coffee date at absolute minute 780, affection 15, money 25. The Tkinter CLI help launches; desktop rendering was not exercised in the headless test environment, and the bundled reference uses text/color placeholders, not artwork. No Actions, runners, uploaded artifacts or live remote download tests. Production parser security, OS isolation, C++/Godot integration and performance remain unverified.
