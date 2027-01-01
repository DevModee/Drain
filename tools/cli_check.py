"""Uses the terminal program as a script would. Usage: cli_check.py PROGRAM DEMO_FOLDER"""
import json
import os
import subprocess
import sys

program, demo = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
home = os.path.join(demo, "home")


def run(*args, code=0):
    done = subprocess.run(
        [program, *args, "--json", "--data", os.path.join(demo, "data-cli"), "--home", home],
        stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding="utf-8", timeout=300,
    )
    if done.returncode != code:
        sys.exit(f"{args} ended with {done.returncode}, not {code}\n{done.stdout}\n{done.stderr}")
    return json.loads(done.stdout)


def folders(things):
    return sorted(t["path"] for t in things)


scan = run("scan")
found = run("list")["items"]
assert found, "nothing to clean in the demo profile"
assert scan["cleanable_bytes"] == sum(t["bytes"] for t in found), (scan, found)
assert run("clean", "--all", code=3)["state"] == "planned"
assert folders(run("list")["items"]) == folders(found), "something moved without --yes"

run("clean", "--all", "--yes")
held = run("held")["items"]
assert held, "nothing reached the quarantine"
assert not any(os.path.exists(t["path"]) for t in held)
run("restore", "--all", "--yes")
assert all(os.path.isdir(t["path"]) for t in held)
assert not run("held")["items"]

run("clean", "--all", "--yes")
assert run("free", "--all", code=3)["state"] == "planned"
assert len(run("held")["items"]) == len(held), "something was deleted without --yes"
run("free", "--all", "--yes")
assert not run("held")["items"]
assert not any(os.path.exists(t["path"]) for t in held)
print(f"{len(found)} found, {len(held)} cleaned, restored and deleted")
