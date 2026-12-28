# OpenModManTsc agent instructions

## Implementation base

- Build on the existing Open Mod Manager application. Reuse its `OmModMan`, Hub, Channel, Package, Preset, Backup, XML formats, utility interfaces, and GUI workflows; conceptual similarity is not reuse.
- Linux and Windows are both required end targets. Port the GUI incrementally to native wxWidgets on both platforms while retaining the Win32 implementation where practical. Do not create a Linux-only product, a second GUI, or a replacement manager alongside OMM. Run the same fixture suite on Windows and Linux before calling a slice cross-platform.
- The rejected parallel `src/tsc` prototype was removed after the OMM portability foundation was established. Its unported snapshot creation, delta activation, journal, and external-change workflows are not OMM features; recover design context from Git history and the superseded ADRs, and port requirements into OMM only through explicit migration decisions and fixtures.
- Keep OMM's per-channel Preset setup/install lists, package identity/hash, sequential package backup/restore, and overlap behavior as the baseline. Prototype-only ordered-modkit activation, content-addressed state, journals, and external-change policies require an explicit migration ADR before becoming OMM behavior.

## Documentation

- Read `GLOSSARY.md` and `docs/adr/` before changing domain behavior. Read `docs/mvp.md` before changing the current porting scope.
- Keep documentation semantically synchronized with the code and confirmed decisions in the same change. Update the canonical document rather than adding a contradictory summary; mark superseded ADRs and point to their replacement.
- Record implemented, partially ported, and not-yet-ported behavior distinctly. Never describe the wxWidgets GUI, legacy package activation, or host build as working without observed verification.

## Build environment detection

Check whether you are running inside the project devcontainer before assuming build tools are unavailable. The devcontainer (`.devcontainer/devcontainer.json`) provides CMake, Ninja, G++, GDB, and all compression/wxWidgets development headers on Debian 12.

**If inside the devcontainer** (Debian 12, tools at standard paths): run the full CMake/CTest build directly. Use a fresh build directory:

```bash
cmake -S . -B build-omm -DCMAKE_BUILD_TYPE=Debug -G Ninja
cmake --build build-omm --parallel
ctest --test-dir build-omm --output-on-failure
```

**If inside the restricted agent sandbox** (no CMake/CTest/wxWidgets, older libstdc++ injected via `LD_LIBRARY_PATH`): do not run `cmake`, `ctest`, or `wx-config`. Direct `g++` fixture tests are allowed when their actual output is observed. Run directly built test binaries with `env -u LD_LIBRARY_PATH <binary>` and investigate any remaining failure before changing code. Give the user the host build commands below.

To detect the environment, check for `cmake` availability: `command -v cmake` or look for `/.dockerenv` combined with Debian 12 (`cat /etc/os-release`).

When the agent sandbox lacks build tools, give the user these commands to run from the repository root on the host. The preferred Linux option is the devcontainer (`.devcontainer/`) which has all dependencies pre-installed. Alternatively, install the zlib, liblzma, and zstd development packages (`sudo apt install zlib1g-dev liblzma-dev libzstd-dev` on Debian/Ubuntu); their `OM_ENABLE_*` options default to ON. Use a fresh `build-omm` directory so stale results cannot be mistaken for current verification:

```bash
cmake -S . -B build-omm -DCMAKE_BUILD_TYPE=Debug
cmake --build build-omm --parallel
ctest --test-dir build-omm --output-on-failure
```

On Windows, use the pinned `vcpkg.json`/`vcpkg-configuration.json` manifest and `x64-windows-static` triplet rather than the legacy MinGW DLL/import-library directories:

```powershell
cmake -S . -B build-omm -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows-static
cmake --build build-omm --config Debug --parallel
ctest --test-dir build-omm -C Debug --output-on-failure
```

GitHub Actions uses `lukka/run-vcpkg@v11` with baseline `42b4d1e6837c17c1208345c539dc3589fa184084` and the `x64-linux`/`x64-windows-static` triplets. The fixture test is `omm_port_tests` with 25 groups covering the full ported domain. Inspect the actual Actions output before claiming verification for any commit; CI results confirm only what the fixture suite covers at that commit. See `docs/mvp.md` for the detailed verification history and `STATUS.md` for current progress.

If only zstd is unavailable, offer the intentional reduced configuration `-DOM_ENABLE_ZSTD=OFF` in the same fresh directory. Retain the exact command/output with any future verification claim rather than inferring coverage for later changes.

For the optional GUI target, install the wxWidgets development package first, then configure `build-omm` with `-DOM_BUILD_WXGUI=ON` and build the `openmodman-wx` target. Run these builds and tests on both Linux and Windows hosts when verifying a cross-platform slice, including the same canonical hash and collision vectors. Distinguish direct sandbox results from host-verified results; Linux fixture success does not prove Windows compatibility.

## Safety

- Use temporary fixtures for implementation tests. Do not run activation, repair, cleanup, migration, or other mutating commands against `/games/Mod Repository/Train Simulator` or the real `koeblv32` modkit without separate explicit approval.
- The real `koeblv32/2.0.0.xml` incorrectly captured `Content/PlayerProfiles.bin` (hash `dba6fc4b0dce96dd`, size 6294, `hadOriginal="false"`). Do not hand-edit or automatically migrate it. Creation review must allow local omission without creating a global exclusion rule.
- Do not commit, push, or alter the real game installation unless explicitly requested.
