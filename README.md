<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="brand/drain-logotipo-claro.svg">
    <img src="brand/drain-logotipo-oscuro.svg" alt="Drain" width="228">
  </picture>
</p>

Drain is a Windows tray app that shows how much disk your builds, coding agents and dependencies use, what grew since last time, and lets you undo every cleanup.

[![Written in Blood](https://img.shields.io/badge/Written_in-Blood-a31d32?style=flat-square)](src/main.blood)

<p align="center">
  <img src="docs/img/panel.png" width="264" alt="Summary panel with 8.3 GB to review in three groups">
  <img src="docs/img/detail.png" width="264" alt="A Cargo incremental cache with its evidence, risk and path">
  <img src="docs/img/quarantine.png" width="264" alt="Two folders in quarantine, each with a restore button">
</p>

<p align="center"><sub>Real captures of version 0.1.0 on a made-up profile from <code>tools/demo.ps1</code>. The interface is in Spanish.</sub></p>

## What it does

You choose the folders. Drain measures them and sorts what it finds into builds, agents and dependencies. It recognizes Cargo, Next.js, Gradle, .NET, Blood, `node_modules`, Python environments, the npm, pnpm and pip caches, T3 Code worktrees, and the Claude Code and Codex profiles.

A folder named `build` or `cache` proves nothing on its own. Drain looks for the project next to it and shows that evidence, the risk and the cost of rebuilding.

In this version, two kinds of folder can be cleaned:

- Cargo's `incremental` cache.
- The webpack cache of Next.js.

Everything else is only measured. Even those two are blocked when they contain a file Drain does not expect, something tracked by Git, a link, or changes from the last ten minutes.

## Cleaning is a move

Cleaning moves the folder to a quarantine on the same disk. It takes no space off the disk until you empty the quarantine, so the panel shows both numbers apart. Restoring works after a restart and never overwrites a folder that came back. Emptying is permanent, covers only what you pick, and asks for its own confirmation. Drain never empties it for you.

Every move checks the folder again by handle, right before acting: same volume, same file ID, and the same names, sizes and dates as in the scan. A record is written before and after, so an interrupted operation is settled on the next start.

## Run it

[Build](#build-and-test) `drain.exe` and open it. It needs Windows 11 x64 and nothing else. There is no installer and no network access.

The [guide](docs/GUIA.md) (in Spanish) covers exclusions, restoring, uninstalling and the current limits. To try Drain without pointing it at real folders:

```powershell
.\tools\demo.ps1 -Root D:\drain-demo
.\drain.exe --data D:\drain-demo\datos --home D:\drain-demo\casa
```

The made-up profile reserves about 6 GB. `-Scale 0.1` makes it a tenth of that.

## Results

| | Result | Target |
| --- | --- | --- |
| Executable | 2.9 MB | under 10 MB |
| Memory in the tray, panel never opened | 1.8 MB (7.0 MB committed) | under 15 MB |
| Memory in the tray, after using the panel | 1.2 MB (15.3 MB committed) | under 15 MB |
| Idle CPU, before and after using the panel | 0.00 % and 0.00 % | under 0.1 % |
| Idle CPU with the panel open | 0.01 % | under 0.1 % |
| First opening | 89 ms | |
| Reopening within 30 seconds, median of 10 | 2.7 ms (2.6 to 3.4) | under 100 ms |
| Reopening after that, median of 5 | 70 ms (65 to 71) | under 100 ms |
| First scan of 10,000 files | 288 ms | |
| Later scans with 10 changes, median of 5 | 242 ms (232 to 247) | under 1 s |

The panel stays ready for 30 seconds after it closes and uses 80 MB while open or ready. Then the window and its graphics memory are released.

Measured on 31 December 2026 with the release build of 0.1.0 and Blood 0.0.28. Ryzen 5 5600G (12 threads), 16 GB, integrated Radeon with driver 31.0.21925.1001, Windows 11 build 26200, SATA SSD.

- Memory is the private working set after 60 seconds of rest. Drain hands unused pages back to Windows when the panel closes, so the private committed figure is listed too.
- Idle CPU is process time over 60 seconds, divided by all 12 threads.
- Opening runs from the click on the tray icon to the return of the first frame with data. It does not include the time the monitor takes to show it.
- Scans run on 10,000 synthetic files in ten projects, with files already in the Windows cache. Each pass changes ten known files. Drain's total is then compared with a separate sum of every file, and the difference with the known change. All six matched.

Repeat them with:

```powershell
blood build drain.bench.main -o build/drain-bench.exe
.\build\drain-bench.exe D:\some-empty-folder
.\tools\bench.ps1 -Exe .\dist-release\drain.exe -Root D:\drain-demo
```

`tools/bench.ps1` needs a demo profile that was already scanned once. It opens and closes the panel, so leave the mouse alone.

## How it is built

The rules, the scanner, the quarantine, the stored state and the interface are Blood, and the window uses Blood's own `ui` package. The entry point is [src/main.blood](src/main.blood).

Two C files are linked into the same executable, because some Win32 calls need callbacks or structures that are simpler to handle there:

- [native/drain_shell.c](native/drain_shell.c): tray icon, single instance, context menu, panel position, start with Windows.
- [native/drain_fs.c](native/drain_fs.c): opening, listing, moving and deleting by handle, without following links.

Neither decides what can be cleaned. The manifest lists each C function Blood may call.

The panel is drawn by WARP, the software renderer included in Windows. On the test machine, the graphics driver kept a thread spinning and 124 MB in use after the window closed. `BLOOD_UI_PREFER_WARP=0` uses the graphics card.

## Build and test

You need [Blood](https://github.com/anomalyco/blood) 0.0.28 and its Windows build tools.

```powershell
blood check
blood lint
blood test
blood build drain.main -o dist-release/drain.exe
```

`tools/release.ps1` runs all of them and writes the version and SHA-256 files. Its executable runs on any Windows 11 PC: it sets `BLOOD_CPU=generic`, since Blood targets AVX2 by default, and links in the Visual C++ runtime. A plain `blood build` needs both on the PC that runs it.

The tests create their own folders and never read your profile. One of them moves a folder between disks and only covers that case when `DRAIN_PRUEBA_OTRO_DISCO` names an empty folder on a second disk.
