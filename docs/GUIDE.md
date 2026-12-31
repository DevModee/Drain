# Drain guide

Drain runs on Windows 11 x64. It is a single executable, works offline and does not ask for administrator rights. [Guía en español](GUIA.md).

## Open it

Copy `drain.exe` to a folder where it can stay, and open it. The first time it looks for projects on every local drive and measures them. That can take a few minutes, so you can close the panel: Drain stays in the tray and tells you when it is done.

If you do not see the icon, look behind the hidden icons arrow.

- Click: open or close the panel.
- Right click: scan, settings and exit.
- F5: scan again.
- Escape: go back one step or close the panel.

The executable is not signed, so SmartScreen may warn you if you downloaded it. Compare its SHA-256 with the one in `SHA256SUMS.txt`.

To use Drain in Spanish, open Settings and choose Español.

## Choose what to clean

**To clean** lists what can be removed, grouped by project. Nothing starts selected. "Untouched for 30+ days" selects only the projects you have left alone for a month. Clicking a drive or a type narrows the list, and clicking a project shows its parts, the evidence and the exact path.

| Tool | What Drain offers |
| --- | --- |
| Rust | `incremental`, `deps` and `build` inside `target`. Your executables stay. |
| Next.js | The webpack and Turbopack caches |
| Node.js | `node_modules`, only with a `package.json` and a lockfile next to it |
| npm | Downloaded packages (`_cacache`) |
| Gradle | `build\intermediates` and the project `.gradle`. Your APKs stay. |
| .NET | `obj` |

Everything else is only measured and shows up in **All**: executables, build outputs, Python environments, agent profiles, sessions, settings and working copies.

A folder is also blocked when Drain finds a file the tool does not create, something tracked by Git, a link to another place, or changes from the last ten minutes. The detail says which one it was.

**Grew** compares two complete scans of the same folders, so it needs a second scan.

## Clean and free

Cleaning takes two steps:

1. The folders move to a quarantine on the same drive. No space is freed yet, and you can put them back.
2. "Free" deletes them for good after a second confirmation. They skip the Recycle Bin.

You can stop after the first step and decide days later from the quarantine at the bottom of the panel. Restoring never overwrites: if a new folder took its place, Drain offers to restore next to it. Drain never empties the quarantine by itself.

After cleaning, the next build takes longer. Reinstall the dependencies of a project before using it again.

## Folders

Settings shows where Drain looks. You can add a folder, or remove one so it stays out. "Do not show again", in the detail of a result, hides that folder until you remove it from the hidden list.

## Stored data

Everything is in `%LOCALAPPDATA%\Drain`: the list of folders, the sizes of the last 30 days and the quarantine records. On other drives, the quarantine is `.drain-quarantine` at the root of the drive. Drain never stores what is inside your files or conversations.

If `state.json` gets damaged, Drain recovers the previous copy, or starts over and keeps the damaged file. The quarantine has its own records.

## Uninstall

1. Restore or delete whatever is in quarantine.
2. In Settings, turn off "Open Drain when Windows starts".
3. Exit from the tray menu.
4. Delete `drain.exe`, `%LOCALAPPDATA%\Drain` and the empty `.drain-quarantine` folders.

If you delete the data while folders are in quarantine, you lose them.

## Try it without risk

`tools\demo.ps1` creates a made-up profile. With `--home`, Drain does not look at your drives or your account. With `--data`, it keeps separate records. Your PC has to allow PowerShell scripts.

```powershell
.\tools\demo.ps1 -Root D:\drain-demo
.\drain.exe --data D:\drain-demo\data --home D:\drain-demo\home
```

It takes about 7 GB of real space, or a tenth with `-Scale 0.1`. To finish, exit Drain and delete `D:\drain-demo`.

## Current limits

- Each scan walks the whole folders. Drain does not watch the disk for changes.
- It does not follow symbolic links or junctions, and does not support network drives.
- Sizes are approximate for folders with shared hard links. The shared part is not counted as recoverable.
- Drain does not check whether your tools can work offline. Clean dependencies when you have a connection.
