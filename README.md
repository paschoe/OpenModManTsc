# Open Mod Manager

OpenModManTsc ports the existing Open Mod Manager application for Train Simulator Classic to Linux and Windows. Both platforms are required end targets. The implementation reuses OMM's Hub, Channel, Package, Preset, Backup, XML, utility, and GUI structure; it is not a second mod manager beside OMM.

The current increment establishes portable utility, XML, hashing, path-collision, and archive seams with fixture tests. The rejected `src/tsc` prototype and its CLI have been removed; their historical design decisions remain in `docs/adr/` and Git history. The full OMM domain classes and dialogs are not yet ported.

## Build and test

The compression options default to ON; set `OM_ENABLE_ZLIB`, `OM_ENABLE_LZMA`, or `OM_ENABLE_ZSTD` to OFF only for an intentionally reduced archive build. Use a fresh build directory so stale results cannot be mistaken for current verification. Build directories matching `build*/` are ignored.

On Linux, install the zlib, liblzma, and zstd development packages, then run:

```sh
cmake -S . -B build-omm -DCMAKE_BUILD_TYPE=Debug
cmake --build build-omm --parallel
ctest --test-dir build-omm --output-on-failure
```

On Windows, the repository's `vcpkg.json` and pinned `vcpkg-configuration.json` provide matching zlib, liblzma, and zstd packages. With vcpkg installed, configure using its toolchain and the `x64-windows-static` triplet so the tests do not depend on the legacy DLL directory:

```powershell
cmake -S . -B build-omm -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows-static
cmake --build build-omm --config Debug --parallel
ctest --test-dir build-omm -C Debug --output-on-failure
```

GitHub Actions uses the same manifest on Linux (`x64-linux`) and Windows (`x64-windows-static`). Run [52103015317](https://github.com/paschoe/OpenModManTsc/actions/runs/52103015317) for commit `0e04854` passed both jobs, with all 10 fixture groups passing on each platform. The simplified workflow also passed both jobs in cleanup run [52103656547](https://github.com/paschoe/OpenModManTsc/actions/runs/52103656547) for commit `be322e8`.

If only the zstd development package is missing, use an intentionally reduced build:

```sh
cmake -S . -B build-omm -DCMAKE_BUILD_TYPE=Debug -DOM_ENABLE_ZSTD=OFF
cmake --build build-omm --parallel
ctest --test-dir build-omm --output-on-failure
```

The fixture test is `omm_port_tests`. Direct Linux normal and ASan/UBSan builds passed all 10 groups on 2026-12-27. The current GUI target and full OMM domain remain unverified; see `docs/mvp.md` for the exact verification boundary.

An optional wxWidgets GUI target is available with `-DOM_BUILD_WXGUI=ON` after installing the wxWidgets development package. It is an initial porting seam, not a completed GUI port.

See [docs/mvp.md](docs/mvp.md) for current scope and verification status, [GLOSSARY.md](GLOSSARY.md) for domain terms, and [docs/adr/](docs/adr/) for decisions.

## Original Open Mod Manager presentation

Open Mod Manager is an open source, generic Mod manager. It stores Mods as directories or packaged archives, backs up original files, restores them safely, supports dependencies and overlaps, and applies sequences of Mods through Presets. Its modular configuration uses human-readable XML files and supports local and online repositories.

## Screenshot

![Open Mod Manager screenshot](screenshot.png)
