# Audacious Discord RPC for Windows + Linux

Show the track playing in [Audacious](https://audacious-media-player.org/) as Discord Rich Presence on Linux and Windows.

## Features

- Uses Discord's `Listening` activity with elapsed playback progress.
- Choose whether Discord emphasizes the player, track title, or artist.
- Optional album-cover lookup through MusicBrainz and Cover Art Archive. Network lookup is opt-in in the plugin settings.
- Clears presence when playback stops or pauses and reconnects through the Discord IPC client.
- Native Linux (`.so`) and Windows (`.dll`) builds. No Discord account token or credentials required.

## Install

Download the archive for your operating system from [Releases](https://github.com/huss2342/audacious-discord-rpc/releases/latest). Use a native Audacious installation that can load third-party plugins, plus the Discord desktop app. Both prebuilt archives target x86-64-v2 CPUs.

| Platform | Archive | Runtime requirements |
| --- | --- | --- |
| Windows | `audacious-discord-rpc-windows-x86_64.zip` | Windows 10 or newer and 64-bit Audacious 4.6.x from the [official download page](https://audacious-media-player.org/download). |
| Linux | `audacious-discord-rpc-linux-x86_64.tar.gz` | Audacious 4.6+ and libcurl. The binary is built on Ubuntu 24.04 and needs compatible glibc and C++ runtimes. Build from source if your distribution cannot load it. |

Release assets include a `SHA256SUMS.txt` file to verify the archive before extracting it. Use `sha256sum --check --ignore-missing SHA256SUMS.txt` on Linux or compare `Get-FileHash .\audacious-discord-rpc-windows-x86_64.zip -Algorithm SHA256` with the Windows entry on PowerShell.

Close Audacious before installing or replacing the plugin.

### Linux

Extract the archive and run the bundled installer from the extraction directory.

```sh
mkdir audacious-discord-rpc-linux-x86_64
tar -xzf audacious-discord-rpc-linux-x86_64.tar.gz -C audacious-discord-rpc-linux-x86_64
cd audacious-discord-rpc-linux-x86_64
bash ./install.sh --plugin ./discord-rpc.so
```

The installer looks up the plugin directory via `pkg-config`, which may require your distribution's Audacious development package. If lookup fails, pass `--plugin-dir` with the full path to your installation's `General` plugin directory. For a system directory you cannot write to, run the same command with `sudo`.

### Windows

In PowerShell, extract the archive and run the bundled installer with write access to the Audacious installation.

```powershell
Expand-Archive .\audacious-discord-rpc-windows-x86_64.zip
Set-Location .\audacious-discord-rpc-windows-x86_64
.\install.ps1 -PluginPath .\discord-rpc.dll
```

For a portable or custom Windows install, pass `-PluginDir` with the full path to its `lib\audacious\General` directory. If PowerShell blocks the downloaded script, you can copy `discord-rpc.dll` into that directory directly.

### Enable in Audacious

Open Discord desktop, then start Audacious. Open **File → Settings → Plugins → General** and enable **Discord RPC**. Some Audacious interfaces expose the plugin list under **Services → Plug-Ins**. Select the plugin's **Settings** to adjust the display mode or opt in to album-cover lookup.

### Update or uninstall

Close Audacious. To update, run the installer again with `--force` on Linux or `-Force` on Windows. The installer backs up the existing plugin beside the replacement. To uninstall from the extraction directory, run `bash ./install.sh --uninstall` or `.\install.ps1 -Uninstall`. Use the same custom directory option if you supplied one during installation.

## Build and test

See the [build and release guide](https://github.com/huss2342/audacious-discord-rpc/blob/main/docs/build-and-release.md) for platform dependencies, source builds, automated tests, and a desktop smoke test. [GitHub Actions](https://github.com/huss2342/audacious-discord-rpc/actions) runs the Windows and Linux suites and attaches coverage reports.

## Privacy

The plugin sends track title, artist, and album metadata to Discord through its local desktop IPC endpoint. Cover lookup is disabled by default. When enabled, it searches MusicBrainz by artist and album and requests artwork metadata from Cover Art Archive using the matching release ID. The plugin does not collect or store a Discord user token.

## Credits and license

This project builds on the MIT-licensed work by onegen and the original Audacious RPC contributors. See [LICENCE](LICENCE) for the copyright notices. Discord IPC uses the MIT-licensed [discord-presence fork](https://github.com/onegen-dev/discord-presence). JSON support uses [Glaze](https://github.com/stephenberry/glaze).

Audacious, Discord, MusicBrainz, and Cover Art Archive are trademarks or services of their respective owners. This project is community-maintained and is not affiliated with them.
