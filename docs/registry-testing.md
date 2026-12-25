# Registry integration
Run locally: python tools/discover.py dusparr/dating-sim-repo-test --db test.sqlite
Expected: two catalogs, no repeated self traversal. No runner or artifact required. Prototype uses public GitHub API and raw content, rejects redirects, pins default-branch commits, bounds requests and response sizes. It does not yet support explicit refs, full schema validation, edge persistence, authentication, retries, mod ingestion or dependency solving. Python is a development harness, not a mod runtime. Do not execute mod-supplied Python.
