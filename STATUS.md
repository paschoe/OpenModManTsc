# Project Status

Port Open Mod Manager (Train Simulator Classic mod manager) to Linux + Windows.
Reuse OMM's architecture — not a rewrite. Both platforms are required end targets.

## Done (cross-platform verified via CI)

- Build system: CMake + vcpkg (zlib, liblzma, zstd), GitHub Actions on Linux + Windows
- Portable utilities: UTF-8/UTF-16 conversion, filesystem, error strings, hashing (XXH3, CRC64, MD5)
- Archive support: store, deflate, LZMA, LZMA2/XZ, Zstd roundtrips
- Path collision detection: Unicode case folding, separator equivalence (ADR 0004)
- Strict persisted number parsing: Backup hashes, Preset values, repository checksums
- Package/Preset/Backup domain: source parsing, saveAs, backup/install/restore roundtrips
- Concrete Channel: XML open/close, library scan, sync install/restore (`execModOps`)
- Concrete Hub: XML, channel discovery, preset management, layout options
- Concrete ModMan: config, recent files, log, Hub lifecycle
- Image codecs: BMP/JPEG/PNG/GIF load/save, thumbnails (vendored, `OM_ENABLE_IMAGE`)
- Repository readers: `OmNetRepo`/`OmNetPack` XML parse/save, legacy schema migration
- Directory monitoring: POSIX inotify + Win32 `ReadDirectoryChangesW` (both fixed and verified)
- Async operations: `queueModOps` + `queuePresets` on POSIX (`std::thread`), Win32 unchanged — CI verified both platforms (`81745fc`)
- Repository networking: `OmConnect` (libcurl) on POSIX — sync/async GET, file download, abort, resume; `OmNetPack::finalizeDownload()` and `supersede()` ported to POSIX — CI verified both platforms (`5bb1bcb`)
- Thread-safety fixes for live monitor + async operations: stop/restart monitor around `_modpack_list` mutations (`reloadModLibrary`, `setLibraryDevmod`, `setLibraryShowhidden`); `_locked_presets` made atomic; test waits for preset worker completion before `deletePreset`. Verified clean under ASan (30/30) and TSan (10/10, zero warnings) in devcontainer — CI verified both platforms (`c21dc63`)
- libcurl in vcpkg.json as optional `networking` feature — installed only when `OM_ENABLE_NET=ON` via `VCPKG_MANIFEST_FEATURES`, so CI (which uses the stub) doesn't pay the curl build cost

## In progress

Nothing currently in flight.

## Not yet done

- wxWidgets GUI: main window, dialogs, wizards, package/repository editors
- Win32 dialog helpers on POSIX (`Om_dlgBox_*` — currently log-only)
- Icon extraction on POSIX (`ExtractIconW` — currently stores path only)
- External-change Ask/Keep/Replace policy (requires migration ADR)
- Snapshot-based Package creation review in GUI
- Real-library migration/repair tooling

## Key docs

- `docs/mvp.md` — detailed scope and verification history
- `docs/adr/` — architecture decisions
- `GLOSSARY.md` — domain terms
