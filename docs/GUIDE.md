# Drain guide

Drain runs on Windows 11 x64, macOS 15 or later on Apple Silicon, and Linux x86_64. It works offline and does not ask for administrator rights. [Guía en español](GUIA.md).

## Open it

- Windows: copy `drain.exe` to a folder where it can stay, and open it.
- macOS: move Drain to Applications and open it. It lives in the menu bar.
- Linux: run `./install.sh` and open Drain from the application menu.

The first time it looks for projects on every local drive and measures them. That can take a few minutes, so you can close the panel: Drain stays in the tray and tells you when it is done.

If you do not see the icon on Windows, look behind the hidden icons arrow. On Linux, GNOME needs the AppIndicator extension. Without a tray, open Drain again to show the panel.

- Click: open or close the panel.
- Right click: scan, settings and exit.
- F5: scan again.
- Escape: go back one step or close the panel.

The downloads are not signed with a paid certificate, so SmartScreen on Windows and Gatekeeper on macOS warn you the first time. Compare the SHA-256 with the one in `SHA256SUMS.txt`, or build Drain yourself.

To use Drain in Spanish, open Settings and choose Español.

## Choose what to clean

**To clean** lists what can be removed, grouped by project. Nothing starts selected. "Untouched for 30+ days" selects only the projects you have left alone for a month. Clicking a drive or a type narrows the list, and clicking a project shows its parts, the evidence and the exact path.

| Tool | What Drain offers |
| --- | --- |
| Rust | `incremental`, `deps` and `build` inside `target`. Your executables stay. |
| Next.js | The webpack and Turbopack caches |
| Node.js | `node_modules`, only with a `package.json` and a lockfile next to it |
| Gradle | `build/intermediates` and the project `.gradle`. Your APKs stay. |
| .NET | `obj` |
| Xcode | The derived data of each project |
| npm, pip, uv, NuGet, Go, CocoaPods | Downloaded packages, and the build cache of Go |
| Cargo | `registry/src` and `registry/cache` |
| Gradle, for all projects | `caches`, and each version in `wrapper/dists` |
| Playwright | Each browser version |
| Hugging Face | Each model and dataset in the hub cache |

**Models.** Hugging Face models can be cleaned one by one. "Select all" and "Untouched for 30+ days" leave them out unless you filter by Hugging Face: they are slow to download again, and their date says when they were downloaded, not when you last used them. Ollama models share files and LM Studio ones may have been copied by hand, so Drain shows their names and sizes in **All** and you remove them from there.

**Caches in another place.** If you moved a cache, Drain follows `CARGO_HOME`, `GRADLE_USER_HOME`, `NUGET_PACKAGES`, `GOMODCACHE`, `GOPATH`, `GOCACHE`, `UV_CACHE_DIR`, `PLAYWRIGHT_BROWSERS_PATH`, `PIP_CACHE_DIR`, `npm_config_cache`, `HF_HOME`, `HF_HUB_CACHE` and `OLLAMA_MODELS`. It does not read the settings files of those tools. On macOS and Linux, a program opened from the desktop may not see the variables of your terminal.

Everything else is only measured and shows up in **All**: executables, build outputs, Python environments, agent profiles, sessions, settings and working copies.

A folder is also blocked when Drain finds a file the tool does not create, something tracked by Git, a link where the tool makes none, or changes from the last ten minutes. The detail says which one it was.

**Grew** compares two complete scans of the same folders, so it needs a second scan.

## Clean and free

Cleaning takes two steps:

1. The folders move to a quarantine on the same drive. No space is freed yet, and you can put them back.
2. "Free" deletes them for good after a second confirmation. They skip the Recycle Bin.

You can stop after the first step and decide days later from the quarantine at the bottom of the panel. Restoring never overwrites: if a new folder took its place, Drain offers to restore next to it. Drain never empties the quarantine by itself.

Both steps go on if you close the panel. The tray icon says how much is left and a notice tells you when it ends. **Stop** finishes the current folder and leaves the others as they were.

After cleaning, the next build takes longer. Reinstall the dependencies of a project before using it again.

## Folders

Settings shows where Drain looks. You can add a folder, or remove one so it stays out. "Do not show again", in the detail of a result, hides that folder until you remove it from the hidden list.

## Stored data

Everything is in `%LOCALAPPDATA%\Drain`, `~/Library/Application Support/Drain` on macOS, or `~/.local/share/drain` on Linux: the list of folders, the sizes of the last 30 days and the quarantine records. On other drives, the quarantine is `.drain-quarantine` at the root of the drive. Drain never stores what is inside your files or conversations.

If `state.json` gets damaged, Drain recovers the previous copy, or starts over and keeps the damaged file. The quarantine has its own records.

## Uninstall

1. Restore or delete whatever is in quarantine.
2. In Settings, turn off "Open Drain when you sign in".
3. Exit from the tray menu.
4. Delete the program, its data folder and the empty `.drain-quarantine` folders.

If you delete the data while folders are in quarantine, you lose them.

## Try it without risk

`tools\demo.ps1` creates a made-up profile. With `--home`, Drain does not look at your drives or your account. With `--data`, it keeps separate records. Your PC has to allow PowerShell scripts.

```powershell
.\tools\demo.ps1 -Root D:\drain-demo
.\drain.exe --data D:\drain-demo\data --home D:\drain-demo\home
```

It takes about 10 GB of real space, or a tenth with `-Scale 0.1`. To finish, exit Drain and delete `D:\drain-demo`. On macOS and Linux use `tools/demo.sh`, which takes about 1 GB.

## Current limits

- Each scan walks the whole folders. Drain does not watch the disk for changes.
- It does not follow symbolic links or junctions: when a folder like `node_modules` is deleted, its links go and what they point to stays. It does not support network drives.
- On macOS and Linux an open file does not stop a folder from moving, as it does on Windows. Drain relies on the ten quiet minutes and on Cargo's own lock, so close your editor and dev servers first.
- On APFS, Btrfs and other systems that share blocks between copies, cleaning can free less than the size shown.
- On Linux with Wayland, the system decides where the panel appears.
- The macOS and Linux builds are experimental.
- Sizes are approximate for folders with shared hard links. The shared part is not counted as recoverable.
- Drain does not check whether your tools can work offline. Clean dependencies when you have a connection.
