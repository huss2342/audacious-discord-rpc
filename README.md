# Audacious Discord RPC for Windows + Linux

Show the track playing in [Audacious](https://audacious-media-player.org/) as Discord Rich Presence on Linux and Windows.

## Features

- Uses Discord's `Listening` activity with elapsed playback progress.
- Choose whether Discord emphasizes the player, track title, or artist.
- Optional album-cover lookup through MusicBrainz and Cover Art Archive. Network lookup is opt-in in the plugin settings.
- Clears presence when playback stops or pauses; reconnects through the Discord IPC client.
- Native Linux (`.so`) and Windows (`.dll`) builds. No Discord account token or credentials required.

## Install

Download a matching `discord-rpc.so` or `discord-rpc.dll` from [Releases](https://github.com/huss2342/audacious-discord-rpc/releases/latest) when a release is available, or build the plugin from source using the steps below. Audacious must be installed outside a sandbox that blocks third-party plugins, and Discord desktop must be running.

### Linux

Install with the helper (uses Audacious's `pkg-config` plugin directory by default):

```sh
./tools/install.sh --plugin ~/Downloads/discord-rpc.so
```

To install into a custom Audacious plugin directory, pass `--plugin-dir`. The helper never invokes `sudo`; use the appropriate privilege explicitly if the target is system-owned:

```sh
sudo ./tools/install.sh --plugin ~/Downloads/discord-rpc.so
```

### Windows

Run PowerShell as a user with write access to the Audacious installation, then:

```powershell
.\tools\install.ps1 -PluginPath "$HOME\Downloads\discord-rpc.dll"
```

Pass `-PluginDir` to select a non-default `lib\audacious\General` directory. Both helpers refuse to overwrite an existing plugin unless `--force` / `-Force` is supplied. With force enabled, the current plugin is backed up beside the replacement.

### Enable in Audacious

Open **Services → Plug-Ins → General**, enable **Discord RPC**, and open **Settings** to adjust the display mode or album-cover lookup. Restart Audacious if its plugin list was already open during installation.

To uninstall, use `./tools/install.sh --uninstall` on Linux or `./tools/install.ps1 -Uninstall` on Windows, with the same custom plugin-directory option if needed.

## Build

Requirements: CMake 3.20+, C++23 compiler, Git, Meson, and Audacious 4.6+ development files. Linux also needs cURL development files to enable optional cover lookup. Windows builds use MSYS2 MINGW64; CMake builds the required Audacious core and uses Windows WinHTTP for cover lookup.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

Linux install destination comes from `pkg-config --variable=plugin_dir audacious`; Windows defaults to `C:/Program Files (x86)/Audacious/lib/audacious/General`. On Windows, set `-DCMAKE_INSTALL_PREFIX=...` to target a custom Audacious root.

## Test and coverage

Run unit and local HTTP transport tests with `ctest --test-dir build --output-on-failure`. Tests cover cache limits/expiry/concurrency, MusicBrainz and Cover Art Archive response handling, image selection, cancellation, worker callbacks, and GET/HEAD/POST/PUT/custom methods, redirects, error statuses, and response limits. Installer helpers have separate Windows and Linux fixture tests.

For Linux line coverage, configure with `-DENABLE_COVERAGE=ON`, build, run CTest, then run `bash tests/check-coverage.sh`. CI enforces at least 96% line coverage across `cover-cache.hpp`, `covers.hpp`, `cover-worker.hpp`, and the cURL transport adapter. The threshold covers isolated plugin logic; live Audacious playback and Discord IPC remain integration paths.

## Privacy

Track title, artist, and album metadata are sent to Discord to display your activity. Cover lookup is disabled by default and, when enabled, sends a search query to MusicBrainz/Cover Art Archive. No Discord user token is collected or stored. The plugin communicates with Discord through its local desktop IPC endpoint.

## Credits and license

This project builds on the MIT-licensed work by onegen and the original Audacious RPC contributors. See [LICENCE](LICENCE) for required copyright notices. Discord IPC uses the MIT-licensed [discord-presence](https://github.com/EclipseMenu/discord-presence) library; JSON support uses [Glaze](https://github.com/stephenberry/glaze).

Audacious, Discord, MusicBrainz, and Cover Art Archive are trademarks or services of their respective owners. This project is community-maintained and is not affiliated with them.
