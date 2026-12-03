# Audacious Discord RPC for Windows + Linux

Show the track playing in [Audacious](https://audacious-media-player.org/) as Discord Rich Presence on Linux and Windows.

![Audacious playing a track, and the same track shown as "Listening to Audacious" on a Discord profile with title, artist, album, and elapsed progress](.github/img/presence.png)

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

Close Audacious before installing or replacing the plugin.

### Linux

Download `SHA256SUMS.txt` from the same release and verify the archive with `sha256sum --check --ignore-missing SHA256SUMS.txt` before extracting it. Run the bundled installer from the extraction directory.

```sh
mkdir audacious-discord-rpc-linux-x86_64
tar -xzf audacious-discord-rpc-linux-x86_64.tar.gz -C audacious-discord-rpc-linux-x86_64
cd audacious-discord-rpc-linux-x86_64
bash ./install.sh --plugin ./discord-rpc.so
```

The installer looks up the plugin directory via `pkg-config`, which may require your distribution's Audacious development package. If lookup fails, pass `--plugin-dir` with the full path to your installation's `General` plugin directory. For a system directory you cannot write to, run the same command with `sudo`.

### Windows

1. Download the Windows ZIP and `SHA256SUMS.txt` from the same GitHub release. In PowerShell, run `Get-FileHash -LiteralPath .\audacious-discord-rpc-windows-x86_64.zip -Algorithm SHA256` from the download folder. Confirm the hash matches the ZIP entry in `SHA256SUMS.txt` before extracting it.
2. With Audacious closed, open the extracted ZIP folder in File Explorer and copy `discord-rpc.dll` to `lib\audacious\General` inside your Audacious installation.
   - The usual destination is `C:\Program Files (x86)\Audacious\lib\audacious\General`. If Audacious is installed under `C:\Program Files\Audacious`, use its `lib\audacious\General` folder.
   - For a portable install, use the `lib\audacious\General` folder in the extracted Audacious distribution. You need write access to the destination. A folder under Program Files may prompt for administrator approval.
3. Start Discord and Audacious, then enable the plugin as described below.

#### Optional PowerShell installer

From the extracted plugin folder, run the installer with write access to the Audacious plugin directory.

```powershell
.\install.ps1 -PluginPath .\discord-rpc.dll
```

Pass `-PluginDir` with the full path to your `lib\audacious\General` directory for portable or custom installations. Starting with v2.4.1, `-PluginPath` is optional when `discord-rpc.dll` is beside `install.ps1`.

Windows may mark scripts extracted from a downloaded ZIP as coming from the internet. If the installer reports that the script is unsigned and `Get-ExecutionPolicy` returns `RemoteSigned`, verify the ZIP hash as described above and review the installer before unblocking that one file.

```powershell
Unblock-File -LiteralPath .\install.ps1
.\install.ps1 -PluginPath .\discord-rpc.dll
```

Use the File Explorer steps if your PowerShell policy still blocks the script. See [Microsoft's guidance on Unblock-File](https://learn.microsoft.com/en-us/powershell/module/microsoft.powershell.utility/unblock-file).

### Enable in Audacious

Open Discord desktop, then start Audacious. Open **File → Settings → Plugins → General** and enable **Discord RPC**. Some Audacious interfaces expose the plugin list under **Services → Plug-Ins**. Select the plugin's **Settings** to adjust the display mode or opt in to album-cover lookup.

![Discord RPC in the Audacious General plugins list; tick its box to enable it](.github/img/plugins-menu.png)

### Update or uninstall

Close Audacious. To update with an installer, add `--force` on Linux or `-Force` on Windows to back up the existing plugin before replacing it. To uninstall, run `bash ./install.sh --uninstall` or `.\install.ps1 -Uninstall` from the extraction folder. Use the same custom directory option if you supplied one during installation.

If you installed manually on Windows, move the old `discord-rpc.dll` out of the `General` folder before copying in an update. To uninstall, remove `discord-rpc.dll` from that folder.

## Build and test

See the [build and release guide](https://github.com/huss2342/audacious-discord-rpc/blob/main/docs/build-and-release.md) for platform dependencies, source builds, automated tests, and a desktop smoke test. [GitHub Actions](https://github.com/huss2342/audacious-discord-rpc/actions) runs the Windows and Linux suites and attaches coverage reports.

## Privacy

The plugin sends track title, artist, and album metadata to Discord through its local desktop IPC endpoint. Cover lookup is disabled by default. When enabled, it searches MusicBrainz by artist and album and requests artwork metadata from Cover Art Archive using the matching release ID. The plugin does not collect or store a Discord user token.

## Credits and license

This project builds on the MIT-licensed work by onegen and the original Audacious RPC contributors. See [LICENCE](LICENCE) for the copyright notices. Discord IPC uses the MIT-licensed [discord-presence fork](https://github.com/onegen-dev/discord-presence). JSON support uses [Glaze](https://github.com/stephenberry/glaze).

Audacious, Discord, MusicBrainz, and Cover Art Archive are trademarks or services of their respective owners. This project is community-maintained and is not affiliated with them.
