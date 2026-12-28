# OMM reuse and Linux/Windows port — current slice

This document describes the current migration, not a completed Train Simulator mod manager. The existing Open Mod Manager application is the implementation base. The rejected parallel `src/tsc` prototype and its CLI/tests have been removed; unported prototype workflows are not current OMM behavior. Their design history remains in Git and the superseded ADRs.

## Confirmed direction

- Reuse OMM's `OmModMan`, Hub, Channel, Package, Preset, Backup, XML formats, utility interfaces, and GUI workflows.
- Adapt the existing GUI to native wxWidgets on both Linux and Windows while retaining Win32 where practical. Both platforms are required end targets.
- Preserve OMM's per-Channel Preset setup/install lists, Package identity/hash, sequential installation, per-Package backups, and overlap restoration as the baseline.
- Port reviewed before/after creation, separate Added/Modified/Deleted review, safe handling of external changes, UTF-8 paths, and useful historical regression cases into OMM through explicit migration decisions.
- Do not recreate the removed prototype or silently adopt its ordered-Modkit activation, content-addressed state, journals, or external-change policies as OMM behavior.

See [ADR 0003](adr/0003-reuse-openmodman-and-port-gui.md) and [ADR 0004](adr/0004-portable-hashes-and-path-collisions.md). Prototype ADRs 0001 and 0002 are superseded and retained only as design history.

## Currently implemented in this slice

- CMake builds existing legacy OMM sources and the portable fixture test.
- Existing `OmVersion`, `OmXmlConf`, and package identity parsing are exercised through their public interfaces with temporary fixtures.
- Linux implementations behind the existing OMM string and filesystem utility interfaces provide UTF-8 conversion and portable path/file operations needed by the next domain port.
- The existing `OmArchive` interface has portable Win32/POSIX guards and UTF-8 entry-path handling. Store-method archives roundtrip through memory and filesystem entries, including repeated extraction, UTF-8 paths, and POSIX attribute restoration. Memory extraction takes an explicit destination capacity; extraction rejects short buffers, truncated payloads, CRC mismatches, invalid entry counts, and post-close access. Stream cleanup and entry-close errors are propagated. This is the archive dependency seam for `OmModPack`, not a ported Package implementation.
- The shared `OmUtilErr.cpp` provides `Om_getErrorStr` on both platforms: existing symbolic Win32 errors on Windows and `std::error_code` messages on POSIX.
- Deflate, LZMA/XZ, and Zstd can be enabled through `OM_ENABLE_ZLIB`, `OM_ENABLE_LZMA`, and `OM_ENABLE_ZSTD`; they default to ON and require development packages. GitHub Actions built all three with vcpkg on Linux and Windows, and the fixtures roundtripped deflate, LZMA, and Zstd payloads on both platforms. LZMA2/XZ remains untested.
- Wide-string `Om_getXXHash3` and `Om_getCRC64` hash the exact original string as UTF-16LE on both platforms. Fixed ASCII, BMP, and astral vectors cover compatibility; invalid UTF-16 is rejected by checked overloads without modifying output. Raw-byte and file-content hashes remain separate. Windows file hashing retains native `CreateFileW` sharing behavior; handle overloads check seek/read failures. The canonical hash fixtures passed on Windows in GitHub Actions; native file-handle behavior has not received a separate integration test.
- Filename extraction accepts both `/` and `\`. Strict checked parsers enforce Backup 16-hex-digit hashes, decimal `uint64` Preset/XML values, and repository 16/32-hex-digit checksums, rejecting malformed, trailing, and overflowing values without modifying output. Legacy `Om_strToUint64` retains its historic `g`–`z` behavior for unported callers; new portable readers must use checked forms. Domain readers have not yet been migrated.
- Unicode path-collision utilities use deterministic Unicode 15.0.0 simple case folding and separator equivalence while preserving original paths. Newer mappings are excluded; `tools/generate_unicode_casefold.py` regenerates the OMM table for a separately reviewed update. Fixtures cover case variants, astral characters, invalid UTF-16, null outputs, and no file modification. Package/Channel enforcement and exact-overlap integration are following slices; `Om_namesMatches` is unchanged.
- `OmModPack` (Package) and `OmModPset` (Preset) now compile and run on Linux. They consume their Channel/Hub context through the new `OmModChanBase`/`OmModHubBase` abstract interfaces (`include/OmModChanBase.h`, `include/OmModHubBase.h`); the Win32 `OmModChan`/`OmModHub` inherit these interfaces so Windows behavior is unchanged, and the `ModChan()`/`ModHub()` accessors keep their concrete return types on Windows via platform-guarded definitions. Package source parsing (directory and `.ozp` archive), `saveAs` archive creation, `makeBackup`/`applySource`/`restoreData` backup-install-restore roundtrips (directory and zip backup modes), and Preset setup/install list management with `repair()` ghost-reference cleanup are exercised through temporary fixtures. A latent bug where directory-backup definition discovery compared full absolute paths against `ModBack.xml` (never matching on any platform) was fixed to compare the filename part.
- The concrete `OmModChan` (Channel) now compiles and runs on Linux for local operations, verified cross-platform on GitHub Actions (Linux + Windows, 17/17 groups). Channel XML open/close, default Library/Backup directory creation, library scanning/reload (directory and `.ozp` sources), package lookup by hash/identity, overlap/dependency analysis, prepare operations, and synchronous `execModOps` (install and restore) are exercised through temporary fixtures against a real `OmModChan` instance. The Channel stores `OmModHubBase*` on POSIX; the Windows constructor/accessor retain concrete `OmModHub*` (out-of-line definition required for MSVC). Live directory monitoring uses a no-op `OmDirNotify` stub on POSIX (`include/OmDirNotifyPosix.h`); explicit `reloadModLibrary()` remains available. Networking, downloads, repository queries, upgrades, and asynchronous `queueModOps` are not ported on POSIX — mutating asynchronous/network entry points fail explicitly and issue `OM_RESULT_ABORT` callbacks. `Om_checkAccess` is now properly implemented on POSIX using the `access()` syscall with meaningful mask definitions (previously a stub returning `false`). Latent bugs fixed: `for(size_t i = 0; i << selection.size(); ++i)` changed to `<` in three places, and `ghostbusterModPack` index check changed from `p != 0` to `p >= 0`.
- The concrete `OmModHub` (Hub) now compiles and runs on Linux for local operations. Hub XML open/load/close, channel discovery from subdirectories, `createChannel`/`deleteChannel`, channel selection and sorting, preset creation/deletion/rename, and layout option persistence are exercised through temporary fixtures against a real `OmModHub` instance (constructed with `nullptr` ModMan on POSIX). Icon extraction (`ExtractIconW`) is Win32-only; POSIX stores the icon source path without extraction. Asynchronous preset execution (`queuePresets`) fails explicitly on POSIX with `OM_RESULT_ABORT` callbacks — Win32 threading is not ported. The `_log()` method is a no-op on POSIX when `OmModMan` is unavailable. The Channel's `notifyNetLibraryStart/Stop` declarations now have POSIX inline no-op definitions (previously declared but undefined on POSIX, a latent link error).
- The concrete `OmModMan` (application orchestration) now compiles and runs on Linux. Configuration load/save (`config.xml`), log file creation (`log.txt`), recent file list management, startup hub list persistence, window rectangle save/load (portable `RECT`), default location, icons size / no-markdown / link-confirm options, log notification callbacks, and Hub lifecycle (`createHub`/`openHub`/`closeHub`/`selectHub`/`activeHub`) are exercised through temporary fixtures against a real `OmModMan` instance. The POSIX home directory uses `$XDG_CONFIG_HOME` or `$HOME/.config/openmodmanager`. Dialog calls (`Om_dlgBox_*`) are Win32-only; POSIX logs errors instead. Log file writing uses `std::ofstream` on POSIX instead of `CreateFileW`/`WriteFile`. A latent bug in `closeHub` was fixed: `_active_hub` was not adjusted after erasing a hub from `_hub_list`, causing out-of-bounds vector access when the active hub index exceeded the new list size. The public `log()` method (declared in the header but never implemented) now wraps `_log()`.
- Checked parsers per ADR 0004 are now enforced in the ported domain readers: `OmModPack::parseBackup` rejects malformed Backup identity/overlap hashes (exactly 16 hex digits) instead of guessing via legacy `Om_strToUint64`, and `OmModPset` uses `attrAsUint64Checked` (decimal `uint64`) for Preset install-list hash lookups with identity fallback. `makeBackup` path construction was moved from hardcoded `\\` concatenation to the portable `Om_concatPaths`.
- Image/thumbnail support is enabled by default through the `OM_ENABLE_IMAGE` CMake option (default ON). The full `OmImage`/`OmUtilImg` stack and vendored jpeg/png/gif codecs compile and run on both Linux and Windows. BMP, JPEG, PNG, and GIF save/load roundtrips, thumbnail generation (file and memory), image type detection, copy semantics, and error paths are exercised through temporary fixtures. Set `OM_ENABLE_IMAGE=OFF` to compile `OmImage` as a header-only stub (`OM_IMAGE_STUB`) whose loading methods fail gracefully; the vendored codecs are not built in that configuration. `OmUtilB64` DataURI encode/decode is portable and always built.
- An optional wxWidgets application target provides the initial native GUI seam. It is not a completed port of `OmUiMan` or the other OMM dialogs and has not been built in the sandbox.

Source presence alone is not evidence that a target builds or runs; see “Verification” below.

## Not yet ported

- `OmModMan` GUI dialogs on Linux. The concrete `OmModMan` core (configuration, recent files, log, Hub lifecycle) now runs on Linux, but the Win32 dialog helpers (`Om_dlgBox_err/wrn/okl/ynl`) are not ported — POSIX logs errors instead. Channel networking, downloads, repository queries, upgrades, asynchronous `queueModOps`, asynchronous `queuePresets`, icon extraction, and live directory monitoring remain Win32-only; POSIX stubs fail explicitly or no-op.
- Integration of checked hash/number parsers and collision utilities into Backup repository and repository readers. Package, Preset, and Channel readers now enforce ADR 0004; repository readers are a following slice.
- LZMA2/XZ archive roundtrips. Direct sandbox coverage is store-only because compression development headers are unavailable there; CI covers deflate, LZMA, and Zstd.
- Existing Win32 dialogs and workflows in wxWidgets, including the main window, property dialogs, wizards, package editor, and repository editor.
- Reviewed snapshot-based Package creation in the OMM GUI.
- External-change Ask/Keep/Replace behavior in OMM. Legacy OMM does not currently provide the removed prototype policy model.
- Prototype ordered-Modkit delta activation, content-addressed state, and journal recovery as OMM features. These require separate design decisions and must not silently replace OMM backup/restore behavior.
- Packed `.ap` import/export or direct `.ap` activation.
- Migration or repair of existing real mod libraries.

## Safety and real data

Use temporary fixtures only. Do not activate, repair, clean, migrate, or otherwise mutate `/games/Mod Repository/Train Simulator` or the real `koeblv32` modkit without separate explicit approval.

The real `koeblv32/2.0.0.xml` incorrectly captured `Content/PlayerProfiles.bin` (hash `dba6fc4b0dce96dd`, size 6294, `hadOriginal="false"`). Do not hand-edit it. Future OMM creation review must permit omitting such a file locally without introducing a global exclusion rule.

## Build and test on the host

CMake, CTest, wxWidgets, and compression development headers are unavailable in the agent sandbox. On Linux, install zlib, liblzma, and zstd development packages (and wxWidgets only for the optional GUI), then run from the repository root in a fresh build directory:

```sh
cmake -S . -B build-omm -DCMAKE_BUILD_TYPE=Debug
cmake --build build-omm --parallel
ctest --test-dir build-omm --output-on-failure
```

On Windows, use the pinned vcpkg manifest and static triplet to obtain matching development libraries without relying on the legacy MinGW DLL/import-library directories:

```powershell
cmake -S . -B build-omm -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows-static
cmake --build build-omm --config Debug --parallel
ctest --test-dir build-omm -C Debug --output-on-failure
```

The GitHub Actions workflow applies the same manifest with `x64-linux` and `x64-windows-static`. Run [52103015317](https://github.com/paschoe/OpenModManTsc/actions/runs/52103015317) for commit `0e04854` passed both jobs; each job completed configure, build, and test and reported `100% tests passed, 0 tests failed out of 1` and `10/10 tests passed`. After removal of the temporary verbose-log wrapper, cleanup run [52103656547](https://github.com/paschoe/OpenModManTsc/actions/runs/52103656547) for commit `be322e8` also reported overall success and successful Linux and Windows jobs.

If only zstd is unavailable:

```sh
cmake -S . -B build-omm -DCMAKE_BUILD_TYPE=Debug -DOM_ENABLE_ZSTD=OFF
cmake --build build-omm --parallel
ctest --test-dir build-omm --output-on-failure
```

For the optional GUI:

```sh
cmake -S . -B build-omm -DCMAKE_BUILD_TYPE=Debug -DOM_BUILD_WXGUI=ON
cmake --build build-omm --parallel --target openmodman-wx
```

Build directories matching `build*/` and Python caches are ignored. Run the same fixture suite on Windows and Linux before calling a slice cross-platform.

## Verification

Direct sandbox verification on 2026-12-27 used clean build directories, `g++ -std=c++17 -Wall -Wextra -Wpedantic` for OMM/C++ and `gcc -std=gnu11` for minizip-ng, with `MZ_ZIP_NO_CRYPTO` and `MZ_ZIP_NO_ENCRYPTION`. All 10 temporary-fixture groups passed in normal and ASan/UBSan builds with leak detection: version/package identity, string/path conversion, filesystem/error formatting, archive roundtrip, corruption rejection, compression availability, canonical hashes, strict persisted numbers, path collisions, and legacy XML roundtrip. Final review added null-output, legacy-parser, and stale-collision regressions; they failed before their fixes and pass afterward. An independent reviewer reproduced the frozen hash vectors and found no blocking issues.

The normal build emitted the existing minizip-ng `mz_os_posix.c:92` unused-parameter warning. The sanitizer build also emitted GCC `std::regex` `-Wmaybe-uninitialized` warnings from standard-library headers; no runtime sanitizer finding occurred. Scoped whitespace checks passed. The sandbox's injected older `libstdc++` must be removed from `LD_LIBRARY_PATH` to run directly built binaries.

GitHub Actions run [52103015317](https://github.com/paschoe/OpenModManTsc/actions/runs/52103015317), commit `0e0485447179331993b21628a098d479a86dc8c7` (`Fix Windows path collision fixture`), passed on 2026-12-27:

- `build-and-test (ubuntu-latest, x64-linux)`: every step succeeded; CTest passed 1/1 and the fixture reported 10/10 groups.
- `build-and-test (windows-latest, x64-windows-static)`: every step succeeded; CTest passed 1/1 and the fixture reported 10/10 groups.

This verifies the portable foundation fixtures with vcpkg-provided zlib, liblzma, and zstd on both CI platforms, including deflate, LZMA, and Zstd archive roundtrips and the canonical hash/collision vectors. The final cleanup changed only the workflow output handling and documentation, not the test source; its public job pages confirm successful Test steps but do not expose the fixture totals without signing in. The final run does not verify a local Windows host, LZMA2/XZ, `OmModPack`, the full OMM domain, or the wxWidgets GUI.

Direct sandbox verification of the Package/Preset/Backup domain slice on 2026-12-28 used the same direct `g++` fixture build (store-only compression, `OM_IMAGE_STUB`). All **15/15 groups passed** in both the normal and ASan/UBSan (leak detection) builds, including the five new domain groups: package source parsing/saveAs, directory and zip backup→install→restore roundtrips, Preset setup lists, Preset ghost-reference repair, and malformed Backup-hash rejection. The sandbox has no CMake, CTest, wxWidgets, or compression development headers.

GitHub Actions CI for commit `a66c4f2` (`Port Package/Preset/Backup domain slice to Linux`) passed both jobs on 2026-12-28, confirmed by the repository owner:

- `build-and-test (ubuntu-latest, x64-linux)`: configure, build, and test succeeded; fixture reported **15/15 groups**.
- `build-and-test (windows-latest, x64-windows-static)`: configure, build, and test succeeded; fixture reported **15/15 groups**. This confirms MSVC compiles the new `OmModChanBase`/`OmModHubBase` inheritance, covariant `OmModHub::findChannel`, and `ModChan()`/`ModHub()` downcast accessors cleanly, with unchanged Win32 UI call sites.

This verifies the Package/Preset/Backup domain slice cross-platform with vcpkg-provided zlib, liblzma, and zstd. The wxWidgets GUI target, LZMA2/XZ, and the concrete Channel/Hub/OmModMan port remain unverified at that commit. Rerun the fresh host commands after later changes and record their observed results here.

Direct sandbox verification of the concrete Channel slice on 2026-12-27 used the same direct `g++` fixture build (store-only compression, `OM_IMAGE_STUB`). All **17/17 groups passed** in both the normal and ASan/UBSan (leak detection) builds, including the two new Channel groups: concrete channel roundtrip (XML open, default Library/Backup creation, library scan, synchronous install/restore via `execModOps`) and concrete channel unsupported ops (POSIX explicit-failure stubs for async/network entry points). This slice also replaced the `Om_checkAccess` POSIX stub (previously returning `false` unconditionally) with a real `access()`-syscall implementation, and updated the corresponding filesystem fixture.

GitHub Actions CI for the Channel slice passed both jobs, confirmed by the repository owner. The initial run caught an MSVC compile error (`C2440`: `static_cast` from `OmModHubBase*` to `OmModHub*` on an incomplete type in the inline `ModHub()` accessor). Fixed in commit `3af7469` by moving the Windows `ModHub()` definition out-of-line into `OmModChan.cpp` (matching the `OmModPack::ModChan()` pattern). The follow-up CI run passed both `x64-linux` and `x64-windows-static` jobs with **17/17 groups**, confirming MSVC compiles the Win32 guards, concrete `OmModHub*` constructor/accessor paths, and the full Channel implementation cleanly.

Direct sandbox verification of the concrete Hub slice on 2026-12-27 used the same direct `g++` fixture build (store-only compression, `OM_IMAGE_STUB`). All **18/18 groups passed** in both the normal and ASan/UBSan (leak detection) builds, including the new Hub group: concrete hub roundtrip (XML open, channel discovery from subdirectories, `createChannel`, preset creation/deletion, channel selection, layout options, POSIX explicit-failure for `queuePresets`). This slice also fixed a latent POSIX link error: the Channel's `notifyNetLibraryStart/Stop` were declared in the header but only defined under `#ifdef _WIN32` in the .cpp — they now have POSIX inline no-op definitions.

GitHub Actions CI for the Hub slice passed both jobs, confirmed by the repository owner — **18/18 groups** on both `x64-linux` and `x64-windows-static`, confirming MSVC compiles the Win32 guards, `HICON` handling, and threading paths cleanly.

A cleanup commit (`b169e0f`) removed the legacy `lib/` (23 MB) and `dll/` (13 MB) directories containing prebuilt MinGW binaries for zlib, liblzma, zstd, libcurl, and OpenSSL. These were never referenced by the CMake build — all dependencies resolve through `find_package`/vcpkg. CI confirmed green after removal.

Direct sandbox verification of the concrete OmModMan slice used the same direct `g++` fixture build (store-only compression, `OM_IMAGE_STUB`). All **19/19 groups passed** in both the normal and ASan/UBSan (leak detection) builds, including the new ModMan group: concrete ModMan roundtrip (config.xml/log.txt creation under `$HOME/.config/openmodmanager`, recent file list with real-file filtering, startup hub list, window rect save/load with portable `RECT`, default location, icons/no-markdown/link-confirm options, log notification callback, `createHub`/`openHub`/`closeHub`/`selectHub`/`activeHub` lifecycle). This slice fixed a latent out-of-bounds bug in `closeHub` (`_active_hub` not adjusted after vector erase) and implemented the previously-declared-but-undefined public `log()` method. GitHub Actions CI run #26 (commit `d612d15`, which included this slice) passed both jobs on 2026-12-27.

Direct sandbox verification of the image codec slice used a direct `g++` fixture build with the full vendored jpeg/png/gif codec stack (no `OM_IMAGE_STUB`, linked against system `libz.so.1`). All **20/20 groups passed** in both the normal and ASan/UBSan (leak detection) builds, including the new image codec roundtrip group: BMP/JPEG/PNG/GIF save+load roundtrips, thumbnail generation from file and memory, PNG lossless pixel-exact roundtrip, image type detection for all four formats, copy constructor/assignment semantics, and error paths (nonexistent file, garbage data). The stub build (`OM_IMAGE_STUB`) continues to pass **19/19 groups**. This slice ported `OmImage::load`/`loadThumbnail` from Win32 `CreateFileW`/`ReadFile` to portable `std::ifstream` on POSIX, fixed the jpeg `bool`/`boolean` type mismatch in `jconfig.h`, replaced `_wfopen` with a portable `__img_fopen` helper, fixed the GIF signature check to accept both GIF87a and GIF89a, and fixed three pre-existing memory leaks in the GIF encode path (orphaned `SColorMap` from `EGifPutScreenDesc`, unfreed `SavedImages` after `EGifSpew`'s internal `EGifCloseFile`, and unfreed file-read buffers in `OmImage::load`). A misaligned `uint32_t` read in `__inplace_rgb_to_rgba` was also fixed. The CMake build was updated to include the previously-missing `jcmainct.c` and `jdmainct.c` JPEG sources (required for `jinit_c_main_controller`/`jinit_d_main_controller` link symbols), and `OM_ENABLE_IMAGE` now defaults to ON. Remaining UBSan warnings are pre-existing in vendored libjpeg (left-shift of negative values in standard IJG code).

GitHub Actions CI for the image codec slice passed both jobs on 2026-12-28, confirmed by the repository owner. The initial run (commit `66dbcc5`, CI run #27) failed on `windows-latest` with `gif_hash.h#L12: Cannot open include file: 'unistd.h'` — the vendored giflib header included `<unistd.h>` unconditionally, which does not exist on MSVC. This was never caught in the sandbox because it is Linux-only. Fixed in commit `43e1253` by guarding the include (`#ifdef _WIN32 → <io.h>`), matching the pattern already present in `egif_lib.c`/`dgif_lib.c`. The follow-up run (CI run #28, commit `43e1253`) passed both `x64-linux` and `x64-windows-static` jobs, confirming MSVC compiles the full vendored jpeg/png/gif codec stack, the `OmImage`/`OmUtilImg` Win32 paths, and the image codec roundtrip fixture cleanly. This is the first slice where the image codecs have been compiled and tested on Windows through the CMake build.
