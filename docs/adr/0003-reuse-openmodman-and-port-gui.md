# Reuse Open Mod Manager and port its GUI

## Context

The `src/tsc` prototype created a second manager, storage format, CLI, and activation model beside the existing Open Mod Manager application. That did not satisfy the requirement to build on OMM. Legacy OMM already provides the desired Hub, Channel, Package, Preset, Backup, XML, archive, and dialog structure, but its domain and GUI code is coupled to Win32.

## Decision

Use the existing OMM application as the implementation base. Reuse its classes, public utility interfaces, XML formats, package/preset/backup behavior, and GUI workflows. Add portable implementations behind those interfaces instead of introducing another manager.

Port the GUI incrementally to native wxWidgets on both Linux and Windows, retaining Win32 where practical. Both platforms are required end targets, not alternative optional outputs. Preserve OMM workflow and dialog responsibilities; this is not a pixel-identical control port or a Wine solution.

The rejected prototype, its CLI, tests, and prototype-only benchmark were removed after the OMM portability foundation was established. Their unported workflows are not OMM features. Recover implementation context from Git history and the superseded ADRs; port requirements into OMM only through explicit migration decisions and fixture tests.

## Migration baseline

- OMM Presets contain per-Channel setup/install lists with Package identity/hash. They are not the prototype's global ordered list of immutable Modkits.
- OMM activates Packages sequentially with per-Package Backup and overlap restoration. It does not implement the prototype's final-state delta planner.
- OMM package hashes identify package filenames; they are not content hashes of every payload file.
- Reviewed before/after creation, separate Added/Modified/Deleted output, external-change decisions, verified copies, UTF-8 path handling, and recovery cases are requirements to map into OMM workflows, not features already present there.
- Packed `.ap` import/export and direct `.ap` activation remain separate later decisions. OMM `.ozp`/`.ozb` archive support is the existing package mechanism to port first.

## Consequences

The verified slices compile and test existing OMM utility/XML/version/package-identity seams, the `OmArchive` interface, and incremental Package/Preset/Backup, Channel, Hub, ModMan, image, and repository-reader ports. ADR 0004 defines the hash, persisted-number, and path-collision contracts; its current Package/Channel enforcement preserves exact-path OMM overlaps while rejecting distinct folded-equivalent paths before file mutation. Direct Linux verification of that enforcement on 2026-12-28 passed 23/23 normal and ASan/UBSan full-image groups and 21/21 image-stub groups. CI for commit `a99ef69` failed both platform jobs on an import fixture that contradicted ADR 0004 (exact-duplicate destinations are allowed); the fixture was corrected in `ba684a8`, which passed both the `x64-linux` and `x64-windows-static` jobs, confirming this enforcement slice cross-platform for the shared fixtures. Earlier foundation runs [52103015317](https://github.com/paschoe/OpenModManTsc/actions/runs/52103015317) for commit `0e04854` and [52103656547](https://github.com/paschoe/OpenModManTsc/actions/runs/52103656547) for commit `be322e8` passed both platform jobs and covered deflate, LZMA, and Zstd with pinned vcpkg dependencies; they do not verify later domain slices. Domain-class porting continues only with portable adapters and observed fixtures for both targets. LZMA2/XZ roundtrips, networking, real-library migration, and the wxWidgets GUI remain unverified or unported as recorded in `docs/mvp.md`.

Prototype ADRs 0001 and 0002 are superseded and retained as design history. Documentation must distinguish reused OMM behavior, migration requirements, and verified implementation status.
