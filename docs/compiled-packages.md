# Compiled packages (proposed design)
Support portable individual .dsmod packages and locally compiled .dspack profiles. Extensions are provisional. Source JSON remains authoritative and editable. No CI runners, build artifacts or binary uploads during current development; package functionality is a product feature, not authorization to publish builds.

## Distribution
A mod package contains a manifest, indexed data and assets, format version, bounded section lengths and hashes. A distributable collection may contain multiple mods with their original identities, dependency metadata and provenance. Redistribution requires appropriate rights. No native code or executable scripts. Portable packages are untrusted input and must undergo validation.

## Local compilation
Resolve a profile, pin package hashes and load order, validate every source and permission, apply deterministic overrides, compile JSON to typed records and declarative instructions (never machine code), intern strings, build ID and event indexes, deduplicate assets by content hash. Publish a candidate atomically after verification. Preserve original mods and previous valid compiled profile. No changes to saves during compilation.

## Runtime format
Versioned little-endian header, section directory with checked offsets and lengths, checksums, string table, typed record tables, instruction tables, indexes and optional independently compressed asset chunks. Prefer memory-mappable uncompressed metadata; stream large media on demand. Never deserialize native pointers or executable objects. Bound all counts, sizes and decompression. Validate compiled instructions and permissions before execution. A local cache is not automatically trusted. Media decoding isolation remains required.

## Cache identity and rebuild
Hash canonical lockfile, ordered source digests, compiler version, engine ABI, schema versions and compilation options. Reuse matching valid cache on startup; rebuild changed profiles locally. First implementation may rebuild whole profile; later add per-mod intermediate cache and incremental linking. Cache is disposable, not a save file. Provide manual rebuild, clear cache, diagnostics and size controls. Use private directories, atomic publication and concurrency locks. Preserve provenance per record for diagnostics and mod attribution.

## UX
Main menu: install/update mods, resolve profile, compile with progress and cancellation, activate only after success. Offline launch from pinned local inputs. Developer loose-file mode and explicit recompile. Command-line pack, compile-profile, inspect and verify commands planned.

## Acceptance
Compare loose and compiled behavior for identical deterministic inputs; reject corrupt offsets, oversized sections, unknown versions, invalid instructions and conflicting mods. Test cache invalidation, interrupted rebuild, rollback, deterministic output and cross-platform portability. Benchmark cold/warm startup, file opens, memory and compilation time with 100, 1000 and 10000 synthetic records. No performance claims until measured.
