# Dev Container

Debian 12 based development environment for OpenModManTsc.

## Included

- CMake, Ninja, G++ (C++17), GDB
- zlib, liblzma, zstd development headers
- wxWidgets 3.2 development headers (for optional GUI target)
- Git, GitHub CLI
- VS Code extensions: C/C++, CMake Tools

## Usage

Open the repository in VS Code and select "Reopen in Container" when prompted,
or run:

```sh
devcontainer up --workspace-folder .
```

Then build and test:

```sh
cmake -S . -B build-omm -DCMAKE_BUILD_TYPE=Debug -G Ninja
cmake --build build-omm --parallel
ctest --test-dir build-omm --output-on-failure
```

For the optional GUI target:

```sh
cmake -S . -B build-omm -DCMAKE_BUILD_TYPE=Debug -G Ninja -DOM_BUILD_WXGUI=ON
cmake --build build-omm --parallel --target openmodman-wx
```
