# Build and test Audacious Discord RPC

Clone the repository and run the commands below from its root.

```sh
git clone https://github.com/huss2342/audacious-discord-rpc.git
cd audacious-discord-rpc
```

Both platforms need CMake 3.20 or newer, Git, and a C++23 compiler. The first configure downloads Glaze and the Discord IPC library. Python 3 runs the loopback HTTP fixture in the test suite.

## Linux

Install a recent GCC toolchain, `pkg-config`, and the Audacious 4.6+ development package for the player you intend to use. The package is normally called `audacious-dev` on Debian derivatives and `audacious-devel` on Fedora. Check the installed version with `pkg-config --modversion audacious`. If it is older than 4.6, get a newer package or build Audacious from source. Install the libcurl development package to include optional album cover lookup and test the native HTTP adapter.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
bash tests/test-install.sh
```

Install the built plugin with `bash tools/install.sh --plugin build/discord-rpc.so` or follow the [README install notes](../README.md#linux) for custom directories and permissions.

## Windows

Open the [MSYS2 UCRT64](https://www.msys2.org/docs/environments/) shell. The official Windows Audacious 4.6.2 build uses the same C runtime. Windows distributions provide the player and its DLLs, so the source build uses Meson to compile the Audacious core and generate the development headers and import library it needs. It builds with Qt, GTK, and D-Bus disabled and uses the extracted source tree directly to avoid copying Unix symlinks. The Windows plugin uses WinHTTP for optional album cover lookup.

From UCRT64, after updating MSYS2 with `pacman -Syu` and restarting the shell if requested, install the build and test tools.

```sh
pacman -S --needed base-devel git \
  mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-gcc \
  mingw-w64-ucrt-x86_64-glib2 mingw-w64-ucrt-x86_64-meson \
  mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-pkgconf \
  mingw-w64-ucrt-x86_64-python

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

From PowerShell, run the installer fixture and, with Audacious closed, install the built plugin.

```powershell
.\tests\test-install.ps1
.\tools\install.ps1 -PluginPath .\build\discord-rpc.dll
```

Use `-PluginDir` for a custom installation. You can also copy `build\discord-rpc.dll` directly into the Audacious `lib\audacious\General` folder. See the [Windows installation steps](../README.md#windows) for destination paths and what to do if PowerShell blocks a downloaded installer.

## CMake installation

`cmake --install build` uses the Audacious `General` plugin directory reported by `pkg-config` on Linux. On Windows, it uses `lib/audacious/General` under `CMAKE_INSTALL_PREFIX`, which defaults to `C:/Program Files (x86)/Audacious`. To set the exact destination on either OS, add `-DAUDRPC_INSTALL_PLUGIN_DIR=/path/to/General` when configuring. Use the installer helpers when replacing an existing plugin so you can keep a backup.

## Coverage and CI

GitHub Actions builds both native binaries and runs the core unit tests, loopback HTTP tests, and installer fixtures on both platforms. The suites cover cover lookup, image selection, cache behavior, worker cancellation, HTTP methods, redirects, error responses, and response limits. The HTTP fixtures use a local server and need no external accounts or service tokens.

Linux CI runs headless Audacious with a test tone and a local Discord IPC fixture that checks listening activity and its removal. Windows CI loads the staged DLL into the official Audacious 4.6.2 portable build and verifies playback of a generated WAV file. It also extracts the release ZIP, marks its installer as an Internet download, and checks the manual copy and single-file unblock steps under Windows PowerShell's `RemoteSigned` policy. Use the desktop smoke test below to check activity in the Discord app.

On Linux with GCC and `gcovr`, run:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DENABLE_COVERAGE=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
bash tests/check-coverage.sh
```

CI enforces 96% line coverage across the cover cache, cover lookup, cover worker, and Linux cURL adapter. The coverage report also records branch coverage. The report does not measure Windows WinHTTP, the installer scripts, or interaction with the Discord desktop app.

## Desktop smoke test

With Discord desktop signed in and activity sharing enabled, install the built plugin and enable **Discord RPC** in Audacious.

1. Play a track with a known title and artist. Check that Discord shows a listening activity with the expected metadata and playback progress.
2. Pause, resume, seek, switch tracks, and stop. The activity should clear while paused or stopped. Allow up to 15 seconds for throttled presence updates.
3. Restart Discord while the track is playing. Check that the activity returns when IPC reconnects.
4. If testing album cover lookup, opt in and play a track with accurate artist and album tags. The fallback logo should display when artwork is unavailable.
5. Disable the plugin. Check that the activity clears.

## Release

Push a version tag from the intended release commit. The tag must match the project version in `CMakeLists.txt`, for example `v2.4.1` for version `2.4.1`. The workflow builds and tests both platforms before publishing the Windows ZIP, Linux tarball, and `SHA256SUMS.txt` to GitHub Releases. Runs on `main` and pull requests attach the archives as workflow artifacts.
