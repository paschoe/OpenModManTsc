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

The verified slices compile and test existing OMM utility/XML/version/package-identity seams and the `OmArchive` interface on Linux and Windows. Ten fixture groups pass in direct Linux normal and ASan/UBSan sandbox builds. GitHub Actions run [52103015317](https://github.com/paschoe/OpenModManTsc/actions/runs/52103015317) for commit `0e04854` also passed all ten groups on `ubuntu-latest` and `windows-latest`, including canonical UTF-16LE identity hashes, strict persisted-number parsing, Unicode path-collision detection, archive roundtrips, corruption, and bounds cases. Cleanup run [52103656547](https://github.com/paschoe/OpenModManTsc/actions/runs/52103656547) for commit `be322e8` passed both platform jobs with the simplified workflow. CI covered deflate, LZMA, and Zstd with pinned vcpkg dependencies. ADR 0004 defines the foundation contracts; Package/Channel enforcement remains a following slice. Domain-class porting proceeds only after remaining threading, image, network, and dialog dependencies have portable adapters for both targets. LZMA2/XZ roundtrips, `OmModPack` compilation, the full OMM domain, and the wxWidgets target remain unverified.

Prototype ADRs 0001 and 0002 are superseded and retained as design history. Documentation must distinguish reused OMM behavior, migration requirements, and verified implementation status.
