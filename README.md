# Open Mod Manager

OpenModManTsc ports the existing Open Mod Manager application for Train Simulator Classic to Linux and Windows. Both platforms are required end targets. The implementation reuses OMM's Hub, Channel, Package, Preset, Backup, XML, utility, and GUI structure; it is not a second mod manager beside OMM.

The port covers the full OMM domain — utilities, archives, hashing, Package/Preset/Backup, Channel, Hub, ModMan, image codecs, repository readers, directory monitoring, and async operations — with fixture tests on both platforms. The GUI port and repository networking remain. The rejected `src/tsc` prototype and its CLI have been removed; their historical design decisions remain in `docs/adr/` and Git history. See [STATUS.md](STATUS.md) for a concise progress overview.

## Build and test

The compression options default to ON; set `OM_ENABLE_ZLIB`, `OM_ENABLE_LZMA`, or `OM_ENABLE_ZSTD` to OFF only for an intentionally reduced archive build. Use a fresh build directory so stale results cannot be mistaken for current verification. Build directories matching `build*/` are ignored.

### Linux — dev container (Debian 12, zero setup)

A pre-configured dev container is available in `.devcontainer/`. Open the repository in VS Code and select "Reopen in Container", or use the [Dev Containers CLI](https://github.com/devcontainers/cli). All dependencies (CMake, G++, zlib, liblzma, zstd, wxWidgets) are pre-installed. See `.devcontainer/README.md` for details.

### Linux — system packages (simplest for local development)

```sh
# Debian/Ubuntu
sudo apt install zlib1g-dev liblzma-dev libzstd-dev

# Fedora
sudo dnf install zlib-devel xz-devel libzstd-devel

# Arch
sudo pacman -S zlib xz zstd
```

Then build:

```sh
cmake -S . -B build-omm -DCMAKE_BUILD_TYPE=Debug
cmake --build build-omm --parallel
ctest --test-dir build-omm --output-on-failure
```

### Linux — vcpkg (matches CI exactly)

```sh
git clone https://github.com/microsoft/vcpkg.git
./vcpkg/bootstrap-vcpkg.sh

cmake -S . -B build-omm -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_TOOLCHAIN_FILE="$PWD/vcpkg/scripts/buildsystems/vcpkg.cmake" \
  -DVCPKG_TARGET_TRIPLET=x64-linux
cmake --build build-omm --parallel
ctest --test-dir build-omm --output-on-failure
```

### Windows — vcpkg (required)

The repository's `vcpkg.json` and pinned `vcpkg-configuration.json` provide matching zlib, liblzma, and zstd packages. With vcpkg installed, configure using its toolchain and the `x64-windows-static` triplet:

```powershell
cmake -S . -B build-omm -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows-static
cmake --build build-omm --config Debug --parallel
ctest --test-dir build-omm -C Debug --output-on-failure
```

GitHub Actions uses vcpkg on both platforms (`x64-linux` and `x64-windows-static`). The fixture test is `omm_port_tests` with 25 groups covering the full ported domain. See [STATUS.md](STATUS.md) for current progress and `docs/mvp.md` for detailed verification history.

If only the zstd development package is missing, use an intentionally reduced build:

```sh
cmake -S . -B build-omm -DCMAKE_BUILD_TYPE=Debug -DOM_ENABLE_ZSTD=OFF
cmake --build build-omm --parallel
ctest --test-dir build-omm --output-on-failure
```

An optional wxWidgets GUI target is available with `-DOM_BUILD_WXGUI=ON` after installing the wxWidgets development package. It is an initial porting seam, not a completed GUI port.

See [STATUS.md](STATUS.md) for a concise progress overview, [docs/mvp.md](docs/mvp.md) for detailed scope and verification history, [GLOSSARY.md](GLOSSARY.md) for domain terms, and [docs/adr/](docs/adr/) for decisions.

## Original Open Mod Manager presentation

Open Mod Manager is an open source, generic Mod manager. It stores Mods as directories or packaged archives, backs up original files, restores them safely, supports dependencies and overlaps, and applies sequences of Mods through Presets. Its modular configuration uses human-readable XML files and supports local and online repositories.

## Screenshot

![Open Mod Manager screenshot](screenshot.png)
