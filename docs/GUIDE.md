# Drain guide

Drain runs on Windows 11 x64, macOS 15 or later on Apple Silicon, and Linux x86_64. It works offline and does not ask for administrator rights. [Guía en español](GUIA.md).

## Open it

- Windows: copy `drain.exe` to a folder where it can stay, and open it.
- macOS: move Drain to Applications and open it. It lives in the menu bar.
- Linux: run `./install.sh` and open Drain from the application menu.
- Without the tray app: see [In a terminal](#in-a-terminal).

The first time it looks for projects on every local drive and measures them. That can take a few minutes, so you can close the panel: Drain stays in the tray and tells you when it is done.

If you do not see the icon on Windows, look behind the hidden icons arrow. On Linux, GNOME needs the AppIndicator extension. Without a tray, open Drain again to show the panel.

- Click: open or close the panel.
- Right click: scan, settings and exit.
- F5: scan again.
- Escape: go back one step or close the panel.

The downloads are not signed with a paid certificate, so SmartScreen on Windows and Gatekeeper on macOS warn you the first time. Compare the SHA-256 with the one in `SHA256SUMS.txt`, or build Drain yourself.

To use Drain in Spanish, open Settings and choose Español.

## Choose what to clean

**To clean** lists what can be removed, grouped by project. Nothing starts selected. "Untouched for 30+ days" selects only the projects you have left alone for a month: no change in the project or its first level of folders, in its build files, and no Git activity. Clicking a drive or a type narrows the list, and clicking a project shows its parts, the evidence and the exact path.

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

**Old projects.** When the projects you left for 30 days add up to more than 1 GB, a notice tells you how much they use, once a week at most. It never cleans anything. To turn it off, use "Tell me about old projects" in Settings.

**Grew** compares two complete scans of the same folders, so it needs a second scan.

## Clean and free

Cleaning takes two steps:

1. The folders move to a quarantine on the same drive. No space is freed yet, and you can put them back.
2. "Free" deletes them for good after a second confirmation. They skip the Recycle Bin.

You can stop after the first step and decide days later from the quarantine at the bottom of the panel. Restoring never overwrites: if a new folder took its place, Drain offers to restore next to it. Drain never empties the quarantine by itself.

Both steps go on if you close the panel. The tray icon says how much is left and a notice tells you when it ends. **Stop** finishes the current folder and leaves the others as they were.

After cleaning, the next build takes longer. Reinstall the dependencies of a project before using it again.

## Programs left in memory

Only on Windows for now. Dev servers, MCP servers, test browsers and compilers can stay open after the terminal or the agent that started them is gone. The **Memory** tab lists them with their project, their age and the RAM they use.

- **Left behind**: the program that opened them is gone, they have no window, nothing is connected to them and they are more than two minutes old.
- **Not sure**: they were opened from Git Bash, which does not say who uses them. Check before closing them.
- **In use**: somebody still has them open. Drain says who and does not let you close them.

Nothing starts selected and Drain never closes anything on its own. Closing asks for confirmation, is immediate and cannot be undone: whatever the program had not saved is lost. Right before closing each one, Drain checks that it is still the same program and that it is still left behind.

Drain looks at known development tools only. Your browser, your editor, your agents and your installed apps are not in the list, even if they use a lot of memory. To tell which project a program belongs to, Drain reads its command line, and never shows or stores it.

To hear about it, turn on "Tell me about programs left in memory" in Settings. It is off by default, starts at 1 GB and comes once a day at most.

## What's new

After an update, Drain opens once on what changed. You can open it again from the tray menu or from Settings, and the arrows move between versions.

## In a terminal

`drain-cli` does the same without the tray app.

- Windows: download `drain-cli.exe`. Run `.\drain-cli` from its folder, or add that folder to your `PATH`.
- macOS: it is inside the app. To call it from anywhere: `sudo ln -s /Applications/Drain.app/Contents/MacOS/drain-cli /usr/local/bin/drain-cli`.
- Linux: `install.sh` leaves it in `~/.local/bin`.

Without a command it opens a screen with the list. Arrows move, space selects, enter opens a project, `o` selects the old ones, `c` cleans, `h` shows the quarantine, `4` the programs left in memory, `w` what's new, `?` lists every key and `q` closes. Cleaning shows a review first, and deleting for good asks you to press space and then enter.

| Command | What it does |
| --- | --- |
| `scan` | Look for what can be cleaned |
| `status` | Summary of the last scan |
| `list [WHAT]` | What can be cleaned, largest first. `--all` adds what is only measured |
| `clean WHAT` | Move it to quarantine |
| `held` | What is in quarantine |
| `restore WHAT` | Put it back. `--aside` restores next to the folder that took its place |
| `free WHAT` | Delete it from quarantine for good |
| `ps` | Programs left in memory, on Windows |
| `stop WHAT` | Close them: a number from `ps`, a name, a project or `--all` |
| `news` | What changed in this version. `--all` shows every one |

WHAT is a project, a folder or an ID from the list. You can also use `--all` or `--tool Rust` for one kind. `list` and `clean` take `--old` too, for projects untouched for 30 days. `clean --all` leaves models out, and so does `--old`. `stop --all` closes only the ones left behind, not the unsure ones.

**Scripts and agents.** With `--json` the answer is JSON, always in English, with sizes in bytes and dates in milliseconds since 1970. This is `list --json`, cut to one folder:

```json
{
  "version": "0.5.0",
  "scanned_at": 1798846799000,
  "partial": false,
  "cleanable_bytes": 3693084672,
  "old_projects_bytes": 792723456,
  "old_projects": 3,
  "quarantine_bytes": 0,
  "freed_bytes": 0,
  "drives": [{ "name": "E:", "free_bytes": 112528207872, "total_bytes": 255983177728 }],
  "items": [
    {
      "id": "12-38f58ab2b227a2784f34b593",
      "project": "atlas",
      "tool": "Rust",
      "what": "Incremental cache",
      "category": "builds",
      "path": "E:\\Dev\\atlas\\target\\debug\\incremental",
      "bytes": 576716800,
      "last_used_at": 1798844719923,
      "cleanable": true,
      "note": ""
    }
  ]
}
```

`clean`, `free` and `stop` never run in a script without `--yes`. Without it, they print what they would do and end with code 3. The other codes are 0 when it is done, 1 when something failed, 2 for a command it does not understand and 4 when another Drain is working.

The tray app and the terminal share the list, the settings and the quarantine. While one moves or deletes folders, the other waits a couple of seconds and then tells you to try again.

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
