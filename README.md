<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="brand/drain-logotipo-claro.svg">
    <img src="brand/drain-logotipo-oscuro.svg" alt="Drain" width="228">
  </picture>
</p>

Drain finds the build caches and dependencies your projects left on every drive, and lets you pick what to clean. It runs on Windows, macOS and Linux, from the tray or from a [terminal](#in-a-terminal).

[![Written in Blood](https://img.shields.io/badge/Written_in-Blood-a31d32?style=flat-square)](src/main.blood)

<p align="center">
  <img src="docs/img/panel.png" width="264" alt="List of projects with their logos and sizes, two of them selected">
  <img src="docs/img/review.png" width="264" alt="Review with 1.2 GB in 4 folders, what happens afterwards and each path">
  <img src="docs/img/freeing.png" width="264" alt="An orb of characters breaking apart while folders are deleted, with the ones left below">
</p>

<p align="center"><sub>Real captures of version 0.3.0 on Windows, on a made-up profile from <code>tools/demo.ps1</code>.</sub></p>

## What it does

Open it and it finds your projects on every local drive. You get one list, largest first, with nothing selected. Filter it by drive or tool, or select in one click everything untouched for 30 days.

| Tool | Offered for cleaning |
| --- | --- |
| Rust | `incremental`, `deps` and `build` inside `target`. The executables stay. |
| Next.js | The webpack and Turbopack caches |
| Node.js | `node_modules` with a `package.json` and a lockfile next to it, from npm, pnpm, Yarn or Bun |
| Gradle | `build/intermediates` and the project `.gradle`. The APKs stay. |
| .NET | `obj` |
| Xcode | The derived data of each project |

It also looks at what each tool shares between projects, in its usual folder or where its environment variable says:

| Shared cache | Offered for cleaning |
| --- | --- |
| npm, pip, uv, NuGet, Go, CocoaPods | Downloaded packages, and the build cache of Go |
| Cargo | Downloaded and unpacked crates |
| Gradle | Downloaded dependencies, and each Gradle version on its own |
| Playwright | Each browser version on its own |
| Hugging Face | Each model and dataset on its own |

Ollama and LM Studio models are listed by name with their size, and you remove them from there. Selecting everything leaves models out, since they are slow to download again.

Everything else is only measured: executables, build outputs, Python environments, the pnpm store, agent worktrees, and the Claude Code and Codex profiles. Drain compares scans too, so you can see what grew.

A folder named `build` or `cache` proves nothing on its own. Drain looks for the project next to it and shows that evidence. A folder is blocked when it holds a file the tool does not create, something tracked by Git, a link where the tool makes none, or changes from the last ten minutes.

Once a week at most, Drain tells you how much is sitting in projects you have not touched for 30 days, if it is over 1 GB. It only tells you. You can turn that off in Settings.

## Programs left in memory

On Windows, the Memory tab lists the dev servers, MCP servers, test browsers and compilers that stayed open after the terminal or the agent that started them was gone, with their project and the RAM they use. Nothing starts selected, and closing asks first. The ones still in use are shown with who uses them, and cannot be closed from Drain. Your browser, your editor and your other apps are not in the list.

<p align="center">
  <img src="docs/img/memory.png" width="264" alt="Memory tab with 129 MB in three programs nobody uses, all selected">
  <img src="docs/img/news.png" width="264" alt="What changed in 0.5.0, under the version drawn with pixels">
</p>

<p align="center"><sub>Left, three programs started for the capture. Right, the screen that opens once after an update.</sub></p>

## In a terminal

`drain-cli` is the same Drain without the window. Run it alone for the screen below, or give it a command.

<p align="center">
  <img src="docs/img/terminal.png" width="720" alt="Drain in a terminal: the logo in ASCII, 3.7 GB that can be cleaned and a list of projects, three of them selected">
</p>

```
drain-cli scan                  look for what can be cleaned
drain-cli list --old            projects nobody touched for 30 days
drain-cli clean storefront      move it to quarantine
drain-cli restore storefront    put it back
drain-cli free --all            delete what is in quarantine for good
drain-cli ps                    programs left in memory, on Windows
drain-cli stop storefront       close the ones of that project
drain-cli news                  what changed in this version
```

Add `--json` to any command to use it from a script or an agent. `clean`, `free` and `stop` ask first, and do nothing without `--yes` when nobody can answer. The [guide](docs/GUIDE.md#in-a-terminal) has the rest.

## Cleaning can be undone

Cleaning moves the folders to a quarantine on the same drive. From there you either restore them or delete them for good to free the space, which asks for its own confirmation. Restoring works after a restart and never overwrites a folder that came back. Drain never empties the quarantine for you.

Moving and deleting go on with the panel closed. The tray says what is left, a notice tells you when it is done, and Stop leaves the rest where it was.

Every move checks the folder again by handle, right before acting: same volume, same file ID, and the same files as in the review. A record is written before and after, so an interrupted operation is settled on the next start.

## Run it

Download it from [Releases](https://github.com/DevModee/Drain/releases/latest) or [build it](#build-and-test).

| System | File | How to open it |
| --- | --- | --- |
| Windows 11 x64 | `drain.exe` | Open it. There is no installer. |
| Windows 11 x64, terminal | `drain-cli.exe` | Run it from a terminal. It does not need `drain.exe`. |
| macOS 15 or later, Apple Silicon | `drain-*-macos-arm64.zip` | Unzip it and move Drain to Applications. |
| Linux x86_64 | `drain-*-linux-x86_64.tar.gz` | Unpack it and run `./install.sh`, or `./drain` in place. |

Linux needs glibc 2.38 or later (Ubuntu 24.04, Fedora 39), a Vulkan driver and a tray. KDE has one, and GNOME uses the AppIndicator extension that Ubuntu includes. Without a tray, open Drain again to show the panel.

On a Mac you can also install it with Homebrew, which adds `drain-cli` to your terminal:

```sh
brew tap DevModee/drain
brew install --cask devmodee/drain/drain
```

The macOS and Linux downloads include `drain-cli`. The [guide](docs/GUIDE.md#in-a-terminal) says where it is.

The macOS and Linux builds are experimental. Every push builds them, runs the tests, opens the panel and uses the terminal version on a [clean machine](.github/workflows/ci.yml), but nobody has used them daily yet. None of the downloads is signed with a paid certificate, so Windows and macOS warn you the first time.

Drain makes no network requests. The interface is in English, with Spanish in Settings.

The [guide](docs/GUIDE.md) covers the quarantine, hiding folders, uninstalling and the current limits. It is also available [in Spanish](docs/GUIA.md). To try Drain without pointing it at real folders:

```powershell
.\tools\demo.ps1 -Root D:\drain-demo
.\drain.exe --data D:\drain-demo\data --home D:\drain-demo\home
```

The made-up profile takes about 10 GB. `-Scale 0.1` makes it a tenth of that. On macOS and Linux, `tools/demo.sh /tmp/drain-demo` creates a smaller one.

## Results

| | Result | Target |
| --- | --- | --- |
| Executable | 3.31 MB (2.72 MB the terminal one) | under 10 MB |
| Memory in the tray, panel never opened | 1.8 MB (7.0 MB committed) | under 15 MB |
| Memory in the tray, after using the panel | 1.2 MB (15.6 MB committed) | under 15 MB |
| Idle CPU, before and after using the panel | 0.00 % and 0.00 % | under 0.1 % |
| Idle CPU with the panel open | 0.01 % | under 0.1 % |
| First opening | 103 ms | |
| Reopening within 30 seconds, median of 10 | 3.2 ms (2.7 to 4.9) | under 100 ms |
| Reopening after that, median of 5 | 97 ms (95 to 115) | under 100 ms |
| First scan of 10,000 files | 281 ms | |
| Later scans with 10 changes, median of 5 | 234 ms (222 to 243) | under 1 s |

The panel stays ready for 30 seconds after it closes and uses 82 MB while open or ready. Then the window and its graphics memory are released.

Measured on 31 December 2026 with the release build of 0.3.0 and Blood 0.0.28, except the size, which is from 0.5.0. Ryzen 5 5600G (12 threads), 16 GB, integrated Radeon with driver 31.0.21925.1001, Windows 11 build 26200, SATA SSD.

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

The rules, the scanner, the quarantine, the stored state and the interface are Blood, and the window uses Blood's own `ui` package. The entry point is [src/main.blood](src/main.blood). The terminal version starts at [src/cli.blood](src/cli.blood), draws with Blood's `tui` package and shares everything else.

Three native files are linked into the same executable, because some system calls need callbacks or structures that are simpler to handle there:

- The shell: tray icon, single instance, menu, notices, panel position and start at sign in. [Win32](native/drain_shell.c), [AppKit](native/drain_shell_mac.m) and [D-Bus](native/drain_shell_linux.c).
- The disk: opening, listing, moving and deleting by handle, without following links. [Windows](native/drain_fs.c), and [macOS and Linux](native/drain_fs_unix.c).
- The programs: listing them with their memory, and closing one by its number and start time. [Windows](native/drain_proc.c), and an [empty version](native/drain_proc_unix.c) for macOS and Linux.

None of them decides what can be cleaned or closed. The manifest lists each C function Blood may call.

On Windows the panel is drawn by WARP, the software renderer the system includes. On the test machine, the graphics driver kept a thread spinning and 124 MB in use after the window closed. `BLOOD_UI_PREFER_WARP=0` uses the graphics card.

## Build and test

You need [Blood](https://github.com/anomalyco/blood) 0.0.28 and its build tools for your system.

```powershell
blood check
blood lint
blood test
blood build drain.main -o dist-release/drain.exe
blood build drain.cli.main -o dist-release/drain-cli.exe
```

On Windows, `tools/release.ps1` runs all of them and writes the version and SHA-256 files. Its executable runs on any Windows 11 PC: it sets `BLOOD_CPU=generic`, since Blood targets AVX2 by default, and links in the Visual C++ runtime. A plain `blood build` needs both on the PC that runs it. It also marks `drain-cli.exe` as a console program. Without that step, Windows runs it with no terminal.

The [workflow](.github/workflows/ci.yml) has the packages and commands for macOS and Linux. There, `tools/pack_macos.sh` and `tools/pack_linux.sh` make the downloads.

The tests create their own folders and never read your profile. One of them moves a folder between disks and only covers that case when `DRAIN_TEST_OTHER_DRIVE` names an empty folder on a second disk.

## Logos

The logos name the tools Drain recognizes. Their shapes come from [Simple Icons](https://simpleicons.org) (CC0) and the Blood repository. Each one is a trademark of its owner, and none of them endorses Drain.
