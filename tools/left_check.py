"""Leaves programs without an owner, as a closed terminal does, and closes them with `drain-cli stop`.
It only touches the ones it starts. Usage: left_check.py PROGRAM EMPTY_FOLDER [--keep]"""
import json
import os
import subprocess
import sys
import time

program, root = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
HIDDEN = 0x08000000
SERVER = """
const size = Number(process.argv[2]), port = Number(process.argv[3])
globalThis.kept = Buffer.alloc(size * 1048576, 7)
if (port) require('http').createServer((_, r) => r.end('ok')).listen(port, '127.0.0.1')
setTimeout(() => process.exit(), 3600_000)
"""
MADE = [
    ("storefront", "vite/bin/vite.js", 40, 47173),
    ("storefront", "@modelcontextprotocol/server-files/dist/index.js", 20, 0),
    ("catalog", "next/dist/bin/next", 30, 47174),
]
# The program in the middle opens the others and leaves.
MIDDLE = "import subprocess,sys,json\nfor c in json.loads(sys.argv[1]): print(subprocess.Popen(c, creationflags=0x08000008, stdin=-3, stdout=-3, stderr=-3).pid)"


def drain(*args, code=0):
    done = subprocess.run([program, *args, "--json", "--data", os.path.join(root, "data")], stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding="utf-8", timeout=60)
    if done.returncode != code:
        sys.exit(f"{args} ended with {done.returncode}, not {code}\n{done.stdout}\n{done.stderr}")
    return json.loads(done.stdout)


def alive(pid):
    return f'"{pid}"' in subprocess.run(["tasklist", "/fi", f"pid eq {pid}", "/fo", "csv", "/nh"], capture_output=True, text=True).stdout


commands = []
for project, script, size, port in MADE:
    path = os.path.join(root, project, "node_modules", *script.split("/"))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(SERVER)
    commands.append(["node", path, str(size), str(port)])
middle = subprocess.run([sys.executable, "-c", MIDDLE, json.dumps(commands)], capture_output=True, text=True, creationflags=HIDDEN)
pids = [int(x) for x in middle.stdout.split()]
owned = subprocess.Popen(commands[0][:3] + ["0"], creationflags=HIDDEN)
try:
    assert len(pids) == len(MADE), middle.stderr
    time.sleep(3)
    mine = {i["pid"]: i for i in drain("ps")["items"] if i["pid"] in pids}
    assert len(mine) == len(pids), mine
    assert all(i["state"] == "in_use" for i in mine.values()), "something that has just started was offered"
    time.sleep(125)
    mine = {i["pid"]: i for i in drain("ps")["items"] if i["pid"] in pids}
    assert [mine[p]["state"] for p in pids] == ["left"] * len(pids), mine
    assert [mine[p]["project"] for p in pids] == [m[0] for m in MADE], mine
    assert mine[pids[0]]["ports"] == [47173] and mine[pids[0]]["name"] == "Vite" and mine[pids[1]]["name"].startswith("MCP ")
    assert all(mine[p]["bytes"] > m[2] << 20 for p, m in zip(pids, MADE)), mine
    print(f"{len(pids)} left in memory")
    if "--keep" in sys.argv:
        print("close them with: drain-cli stop", *pids)
        pids = []
        sys.exit()
    assert drain("stop", str(pids[0]), code=3)["state"] == "planned" and alive(pids[0]), "it closed without --yes"
    done = drain("stop", *map(str, pids), "--yes")
    assert done["state"] == "done" and not done["failed"] and not any(map(alive, pids)), done
    # The same project, with somebody still there.
    drain("stop", str(owned.pid), "--yes", code=1)
    assert owned.poll() is None, "it closed something in use"
    print("closed, and the one in use stayed")
finally:
    for pid in [*pids, owned.pid]:
        subprocess.run(["taskkill", "/f", "/pid", str(pid)], capture_output=True)
