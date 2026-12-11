# SimpleCraft Launcher

**A lightweight Minecraft launcher for Windows — download, install, manage and launch, all in one place.**

SimpleCraft Launcher is a portable Minecraft launcher for Windows. It brings vanilla Minecraft, Forge / Fabric / NeoForge / OptiFine loaders, modpacks, mods and resource packs into a single native Win32 interface. No installer, no Electron, no .NET runtime — just unzip and run.

![Platform](https://img.shields.io/badge/platform-Windows-0078D6?logo=windows)
![C++](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=c%2B%2B)
![Version](https://img.shields.io/badge/version-1.6.4.1-brightgreen)

## Features

- 🧱 **Vanilla & mod loaders** – install and manage vanilla Minecraft, Forge, Fabric, NeoForge and OptiFine.
- 📦 **Modpacks, mods & resource packs** – browse, download and install community content. Mods are renamed to `[Name] slug-gameVersion-modVersion`.
- 🌐 **Mirrors & community sources** – game and loader files use the BMCLAPI mirror; mods and resource packs use Modrinth and CurseForge.
- ⬇️ **Staged downloads** – version JSON, libraries, assets, loader installation and game installation are shown as separate stages.
- 🧵 **Multi-threaded segmented downloads** – configurable concurrency, retries, resume support and cancellation that removes partial `.part` files while keeping completed files.
- ✅ **Auto-select after download** – the new version is selected automatically, but the game is not launched until you click Start.
- 🎮 **Launch control** – memory, JVM arguments, resolution, fullscreen, Java priority and launcher visibility.
- 🪟 **Wait for the game window** – stays on the progress page until the Minecraft window appears. Hidden or minimized game windows are restored and brought to the front.
- 🧩 **Version settings & mod management** – open version, saves, mods and screenshots folders; complete resources, export a launch script or delete a version. The mod list supports searching and deleting; it is disabled for vanilla versions.
- 🎨 **Offline skins** – local skin resource packs are supported across multiple game versions.
- 🪵 **Logging & diagnostics** – timestamped launcher logs (`YYYY.M.D-HH.MM.log`), game console logs and quick access to the log folder on failure.
- 📦 **Portable by design** – settings, game files and logs stay inside the application folder; no registry entries.
- ⚙️ **Useful extras** – custom launcher text, download thread count, download source, version isolation and reset-to-defaults.

## Usage

### First Launch

1. Extract the release archive to any folder.
2. Run `SimpleCraft Launcher.exe`.
3. Enter a player name on the launch page.
4. The launcher detects installed Java runtimes; if none is available, it will try to download and configure one.

### Downloading a Game

1. Open the **Download** page.
2. Select **Vanilla** and search for the desired Minecraft version.
3. Click Download and wait for the version JSON, libraries, assets and client files to finish.
4. The new version is selected automatically, but the game does not start automatically.

### Installing a Loader

1. Open the version details.
2. Expand Forge, Fabric, NeoForge or OptiFine.
3. Choose a loader version and click Install.
4. Return to the launch page and select the loader version.

### Launching the Game

1. Select a version on the launch page.
2. Click **Launch Game**.
3. The launcher stays on the progress page while waiting for the Minecraft window.
4. Once the window appears, the launcher returns to the launch page and applies the configured visibility behavior: keep, minimize or close.

### Managing Mods and Resource Packs

- Use the Download page to search for and install mods, resource packs or modpacks.
- Open **Version Settings → Mod Management** to search and delete mods for a specific version.
- Mod management is unavailable for vanilla versions and becomes available for Forge, Fabric, NeoForge and similar versions.

## Interface

| Page | Purpose |
| --- | --- |
| Launch | Player name, version selection, launch button and current version info |
| Download | Vanilla versions, loaders, modpacks, mods and resource packs |
| Settings | Java, memory, downloads, launcher behavior, custom text and reset options |
| More | Logs, help and about |
| Version Settings | Version info, folder shortcuts, resource completion, script export, deletion and mod management |

## File Structure

```
SimpleCraft Launcher/
├── SimpleCraft Launcher.exe
├── Launcher/
│   ├── Settings.ini
│   ├── log/
│   │   ├── 2026.11.45-14.00.log
│   │   └── 2026.11.45-14.00-game.log
│   └── LatestLaunch.bat
└── Minecraft/
    ├── versions/
    │   └── <version>/
    │       ├── <version>.json
    │       ├── <version>.jar
    │       ├── mods/
    │       ├── resourcepacks/
    │       ├── saves/
    │       └── screenshots/
    ├── libraries/
    └── assets/
```

> 
> The actual locations of `mods`, `saves` and `screenshots` depend on the version isolation setting. They may be inside the version folder or directly under `Minecraft`.

## Technical Details

- Native C++17 / Win32 application, statically linked, with no Electron or .NET dependency.
- WinHTTP-based downloader with range requests, concurrent downloads, retries, resume support and cancellation cleanup.
- Launch arguments are generated from the version JSON, including `inheritsFrom` merging, natives extraction and Forge Bootstrap `ignoreList` handling.
- The launcher monitors the Java process and game window after launch. It leaves the progress page only after the window appears, and restores hidden or minimized windows.
- Community content comes from Modrinth and CurseForge; game and loader files prefer the BMCLAPI mirror.

## Building from Source

### Requirements

- Windows Vista/7/8/10/11
- MinGW-w64 with `g++` and `windres` available in `PATH`
- Visual Studio is not required

### Compilation

```
git clone <repository-url>
cd SimpleCraft-Launcher
Build.bat
```

The build produces `SimpleCraft Launcher.exe`, which can be run directly.

> 
> **Build script encoding:** `Build.bat` is currently saved as GBK/ANSI 936 so its Chinese messages display correctly in a Chinese Windows `cmd`. GitHub and VS Code default to UTF-8, so the script may look garbled there. Reopen it as GBK, or convert it to UTF-8 without BOM and change `chcp 936` to `chcp 65001`.

## Known Issues

- Offline mode only; Microsoft account login is not included.
- Some legacy Forge versions, especially 1.8.9, may fail to install because of differences in download sources and version naming.
- Mod dependencies are not resolved automatically; some mods require manually installed prerequisite libraries.
- Community search and downloads depend on the availability of Modrinth, CurseForge and BMCLAPI, and may fail under rate limits or network issues.
- Windows only.
- The UI is currently Simplified Chinese only.

## Author

Elias — [https://github.com/LittleElias](https://github.com/LittleElias) or Elias — [https://github.com/LittleElias](https://github.com/LittleLittleElias).

Happy crafting! ⛏️

---

Minecraft is a trademark of Mojang Studios. This project is not affiliated with Mojang Studios or Microsoft.
