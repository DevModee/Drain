"""Plays the part of a Linux tray: checks that Drain joins it, opens from it and answers its menu.

Usage: dbus-run-session -- python3 tools/tray_check.py ./drain DEMO_FOLDER SHOTS_FOLDER
Needs python3-dbus, python3-gi and, for the pictures, ImageMagick.
"""

import subprocess
import sys
import time

import dbus
import dbus.mainloop.glib
import dbus.service
from gi.repository import GLib

WATCHER = "org.kde.StatusNotifierWatcher"
NOTES = "org.freedesktop.Notifications"
ITEM = "org.kde.StatusNotifierItem"
MENU = "com.canonical.dbusmenu"

exe, demo, shots = sys.argv[1:4]
dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
context = GLib.MainContext.default()
items, notes = [], []


class Watcher(dbus.service.Object):
    @dbus.service.method(WATCHER, in_signature="s", sender_keyword="sender")
    def RegisterStatusNotifierItem(self, service, sender=None):
        items.append(str(service))


class Notes(dbus.service.Object):
    @dbus.service.method(NOTES, in_signature="susssasa{sv}i", out_signature="u")
    def Notify(self, app, old, icon, title, body, actions, hints, wait):
        notes.append((str(title), str(body)))
        return 7

    @dbus.service.signal(NOTES, signature="us")
    def ActionInvoked(self, note, key):
        pass


def wait(ready, seconds=30):
    end = time.time() + seconds
    while time.time() < end:
        while context.iteration(False):
            pass
        if ready():
            return True
        time.sleep(0.05)
    return False


def run(ms):
    wait(lambda: False, ms / 1000)


def picture(name):
    subprocess.run(["import", "-window", "root", f"{shots}/{name}.png"], check=False)


def start(*extra):
    return subprocess.Popen([exe, "--data", f"{demo}/data", "--home", f"{demo}/home", "--trace", f"{shots}/trace.txt", *extra])


def windows():
    out = subprocess.run(["xwininfo", "-root", "-tree"], capture_output=True, text=True).stdout
    ids = [line.split()[0] for line in out.splitlines() if '"Drain"' in line]
    return [i for i in ids if "IsViewable" in subprocess.run(["xwininfo", "-id", i], capture_output=True, text=True).stdout]


names = [dbus.service.BusName(WATCHER, bus), dbus.service.BusName(NOTES, bus)]
watcher, center = Watcher(bus, "/StatusNotifierWatcher"), Notes(bus, "/org/freedesktop/Notifications")

app = start("--tray")
assert wait(lambda: items), "Drain did not join the tray"
item = bus.get_object(items[0], "/StatusNotifierItem")
props = dbus.Interface(item, "org.freedesktop.DBus.Properties").GetAll(ITEM)
w, h, pixels = props["IconPixmap"][0]
assert w == h == 32 and len(pixels) == 32 * 32 * 4 and any(pixels), "the icon is empty"
assert props["Menu"] == "/MenuBar" and props["ToolTip"][2].startswith("Drain")

menu = dbus.Interface(bus.get_object(items[0], "/MenuBar"), MENU)
wait(lambda: False, 2)
layout = menu.GetLayout(0, -1, dbus.Array([], signature="s"))[1]
labels = {str(kid[1].get("label", "-")): int(kid[0]) for kid in layout[2]}
print("menu:", labels)
assert {"Open", "Settings", "Exit"} <= set(labels), "the menu lacks options"
assert not windows(), "the panel opened on its own"

dbus.Interface(item, ITEM).Activate(0, 0)
assert wait(windows), "the panel did not open from the icon"
run(6000)
picture("linux-list")
dbus.Interface(item, ITEM).Activate(0, 0)
assert wait(lambda: not windows()), "the panel did not close from the icon"
menu.Event(labels["Settings"], "clicked", dbus.String("", variant_level=1), 0)
assert wait(windows), "Settings did not open the panel"
run(1500)
picture("linux-settings")
dbus.Interface(item, ITEM).Activate(0, 0)
assert wait(lambda: not windows())

# Opening it a second time shows the panel of the first.
second = start()
assert second.wait(10) == 0 and wait(windows), "the second one did not call the first"
run(500)
print("notices:", notes)
menu.Event(labels["Exit"], "clicked", dbus.String("", variant_level=1), 0, ignore_reply=True)
assert wait(lambda: app.poll() is not None, 15), "Exit did not close Drain"
assert app.returncode == 0, app.returncode
print("tray ok")
