# Placement candidate prototype
The trusted host supplies a Tags store, location metadata map and character ID to tools.placement.candidates. Selectors accept location (optional exact ID), all_tags, any_tags, exclude_tags, allow_all. Exact IDs may be combined with filters. Locations must opt into allow_ambient and may require or exclude character tags. Missing locations produce no candidates. Output is sorted by stable ID. This is eligibility only: no scheduling, occupancy, world boundaries, travel, weights, permissions or runtime scripting integration. Host must validate location metadata. See docs/cross-mod-placement.md for proposed future syntax.

The integrated world host now implements deterministic daily schedules, world scope, capacity and busy-character retention. See world.md.
