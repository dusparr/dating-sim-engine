# Installation planning prototype
From repository root: python -m tools.plan dusparr/dating-sim-repo-test fixture.extension
Expected: fixture.core and fixture.extension, pinned manifest origins. Adding fixture.conflict must fail. The index replaces its previous snapshot only after successful discovery. This is a metadata-only plan, not a package lockfile: package hashes, signatures, downloads, full catalog validation, explicit refs and production database integration remain pending. No runners or artifacts.
