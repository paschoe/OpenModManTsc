# OpenModManTsc MVP increment

This increment adds a portable C++17 core and CLI next to the unchanged Win32 legacy application. It is a vertical slice, not the complete specification.

## Implemented

- Recursive before/after snapshots with XXH3-64 file hashes (change detection, not a cryptographic signature).
- Added, modified, and deleted file detection with normalized relative paths.
- Validated UTF-8 paths and command-line arguments with deterministic Unicode 15.0 simple case folding for collision detection.
- Immutable, hash-verified XML modkit manifests.
- Content-addressed blob storage with deduplication.
- Route and scenario profiles with pinned modkit versions and hashes.
- Declared dependency ranges, missing dependency checks, and cycle detection.
- Deterministic load ordering using dependencies and `assets -> route -> rollingstock -> scenario`.
- Per-file overrides for conflicting content hashes.
- Final-state delta activation without an intermediate route restoration.
- Hash-verified backups of pre-existing files and restoration when a profile no longer needs them.
- Append-only write-ahead journal with prepared, applied, and rolled-back states, grouped status writes, legacy XML recovery, and conservative truncation handling.
- Streaming file copies with XXH3 verification in one read pass and atomic temporary-file replacement.
- Throttled CLI progress and a synthetic 20,000-file activation/delta benchmark script.
- Detection of external changes to managed files before writing; uncertain recovery states stop for a manual decision.

## Deliberately not included in this increment

- Graphical user interface.
- Read-only structure discovery, installation scanning, and storage of mapping rules.
- Granular per-file inclusion/exclusion in the creation review list.
- Clean baseline manifest creation and validation.
- SteamCMD download or activation.
- Automatic dependency resolution or automatic updates.
- Modkit update migration assistant.
- Process detection for a running game.
- Cross-process lockfiles, heartbeat handling, and hash revalidation during long operations.
- Running-game detection and automatic stale-lock cleanup.
- Durable fsync handling for power-loss guarantees and temporary-file cleanup after a crash.
- ZIP import/export.
- Garbage collection of unreferenced store blobs, including retired original-backup blobs.
- A measurable performance benchmark on multi-GB mods.
- Productive use with a real Train Simulator installation.

The legacy Code::Blocks/Win32 project is not built by the new CMake build.

## Build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

A synthetic benchmark with 20,000 files and a delta switch containing 100 changes is available as an optional maintainer tool:

```sh
python3 tools/benchmark_activation.py --cli ./build/openmodman-tsc --files 20000 --delta-changes 100
```

The benchmark measures modkit creation, initial activation, a normal full copy, and the delta activation. Python is needed only for this tool and the Unicode table generator, not for building or running the manager.

New activations use the append-only `journal.log`; `journal.xml` is accepted only for legacy recovery. Truncated or corrupt records and the simultaneous presence of both journal formats stop for a manual decision. Flushing journal records does not provide the deferred fsync/power-loss guarantee.

## CLI example

```sh
openmodman-tsc init --library ./library --game /path/to/TrainSimulator
openmodman-tsc diff --before ./mock-before --after ./mock-after
openmodman-tsc modkit-create --library ./library --id route-a --name "Route A" --version 1.0.0 --category route --before ./mock-before --after ./mock-after --accept
openmodman-tsc profile-create --library ./library --id route-a-profile --name "Route A" --kind route
openmodman-tsc profile-add --library ./library --profile route-a-profile --modkit route-a --version 1.0.0
openmodman-tsc activate --library ./library --profile route-a-profile
openmodman-tsc status --library ./library
```

`modkit-create` requires `--accept` for added or modified files and the separate `--accept-deletions` flag when the diff contains deletions. Use `diff` first to review the changes. In case of a content conflict, `activate` stops before writing. After reviewing the candidates, set an explicit winner with `profile-override` and activate again.

All mod file paths inside manifests are relative and stored as UTF-8. The absolute game path is also stored as UTF-8 in the local `installation.xml`; the library location is represented by that file's parent directory. Symbolic links in snapshots and activation paths are rejected in this increment. Parent components, absolute paths, control or reserved Windows characters, trailing spaces/dots, and Windows device names remain invalid. Modkit and profile IDs as well as modkit versions and dependency bounds still use lowercase ASCII letters, digits, `-`, `_`, and `.` and must be portable path components. Path identity uses the deterministic Unicode 15.0 common and simple case-fold mappings, so case variants are detected consistently on Windows and Linux without depending on the system locale. Full multi-character case folds are not applied. The table can be regenerated with `python3 tools/generate_unicode_casefold.py`; Python and network access are needed only for that maintainer task, not for building or running the manager. The Unicode data notice is included in `tools/UNICODE-NOTICE.txt`.
