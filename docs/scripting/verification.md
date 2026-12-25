# Local prototype verification

Source-only development, no GitHub Actions, runners or uploaded artifacts.

The 29 existing Python tests were fetched from the previous main commit and passed in a local scratch checkout. After integrating the world runtime, the complete fetched Python suite passed 44 tests. This includes cross-mod tag/placement chains, permissions, event budget rollback, timed tags, dialogue cursor preservation, capacity, busy participant behavior, include cycle/path safety, and identical world event traces when loading loose definitions or the packed profile. The four world example JSON documents also passed Draft 2020-12 schema validation using local references.

Commands: `PYTHONDONTWRITEBYTECODE=1 python -m unittest discover -s tests -v`, `PYTHONDONTWRITEBYTECODE=1 python -m tools.world_demo`. Temporary binary fixtures generated within tests are discarded. C++ build, live GitHub provider requests and production security/performance remain unverified.
