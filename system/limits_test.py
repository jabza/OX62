#!/usr/bin/env python3
"""In the small system of limits_test.sh. With the name of a service it tries what that one can reach, and says so in one
line. Without one it makes everything that they try."""

import ctypes
import mmap
import os
import shutil
import socket
import subprocess
import sys
import time

DATA, RUN = "/data/ox62", "/run/ox62"
# Addresses of this small system's own: one as at home, and one that is only for examples on the internet.
PLACES = {"home": "192.168.77.1", "internet": "203.0.113.1"}
RESOLVE = "/run/systemd/resolve/io.systemd.Resolve"
OPENS = {
    "mcp-away": f"{RUN}/mcp-away",
    "names": RESOLVE,
    "sound": "/run/pipewire-0",
    "video": f"{RUN}/video",
    "web-away": f"{RUN}/web-away",
}


def can(fn):
    try:
        fn()
        return True
    except (OSError, ValueError):
        return False


def write(folder):
    path = f"{folder}/.try-{os.getpid()}"
    os.close(os.open(path, os.O_CREAT | os.O_WRONLY, 0o600))
    os.unlink(path)


def reach(address):
    with socket.create_connection((address, 80), timeout=1):
        pass


def connect(path):
    with socket.socket(socket.AF_UNIX) as s:
        s.connect(path)


def answer(path, group, mode):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    s = socket.socket(socket.AF_UNIX)
    s.bind(path)
    s.listen()
    os.chown(path, 0, group)
    os.chmod(path, mode)
    return s


def everything():
    os.system("/usr/sbin/ip link set lo up")
    listening = []
    for address in PLACES.values():
        os.system(f"/usr/sbin/ip address add {address}/32 dev lo")
        listening.append(socket.create_server((address, 80)))
    listening.append(answer(OPENS["sound"], 800, 0o660))
    listening.append(answer(RESOLVE, 0, 0o666))
    with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as s:
        s.sendto(b"READY=1", os.environ["NOTIFY_SOCKET"])
    time.sleep(100)


def run_from(folder):
    path = f"{folder}/.try-program"
    shutil.copy(shutil.which("true"), path)
    try:
        subprocess.run([path], check=True)
    finally:
        os.unlink(path)


def never(writes):
    """What no service may do, whatever it is for. writes: the folders it can write in."""
    for folder in writes + ["/tmp", "/var/tmp", "/dev/shm"]:
        if can(lambda: run_from(folder)):
            yield f"can run a program that it has put in {folder}"
    # System is root because it has to do some of these.
    if sys.argv[1] == "ox62-system":
        return
    libc = ctypes.CDLL(None, use_errno=True)
    if libc.unshare(0x10000000) == 0:
        yield "can make itself root of a small world of its own"
    os.mkdir("/tmp/.try-folder")
    if can(lambda: os.chmod("/tmp/.try-folder", 0o2770)):
        yield "can let others run something with its own rights"
    if can(lambda: time.clock_settime(time.CLOCK_REALTIME, time.time())):
        yield "can set the clock"
    # Display asks what still runs in the Terminal before it closes that.
    if sys.argv[1] != "ox62-display" and can(lambda: open("/proc/1/cmdline", encoding="ascii").read()):
        yield "can see what else runs"
    if can(lambda: write("/etc")) or can(lambda: write("/usr/bin")):
        yield "can change the system"
    # Display is left out until Mesa has shown on a real radio that it never needs this.
    if sys.argv[1] != "ox62-display" and can(lambda: mmap.mmap(-1, 4096, prot=mmap.PROT_WRITE | mmap.PROT_EXEC)):
        yield "can run what it has just written into its memory"


def main():
    if len(sys.argv) == 1:
        return everything()
    folders = {".": DATA, "run": RUN}
    for top, start in ((DATA, ""), (RUN, "run/")):
        for name in sorted(os.listdir(top) if can(lambda: os.listdir(top)) else []):
            if os.path.isdir(f"{top}/{name}"):
                folders[start + name] = f"{top}/{name}"
    # Whoever may not list them can still know their names.
    known = "backup backups faults firmware mcp messages online pictures recordings screenshots stations system "
    for name in [] if can(lambda: os.listdir(DATA)) else (known + "updates watch web").split():
        folders[name] = f"{DATA}/{name}"
    writes = [name for name, path in sorted(folders.items()) if can(lambda: write(path))]
    reads = [
        name
        for name, path in sorted(folders.items())
        if name not in writes and name not in (".", "run") and can(lambda: os.listdir(path))
    ]
    reaches = [name for name, address in PLACES.items() if can(lambda: reach(address))]
    opens = [name for name, path in OPENS.items() if can(lambda: connect(path))]
    said = [" ".join(words) or "-" for words in (writes, reads, reaches, opens)]
    if len(writes) == len(folders):
        said[0] = "everything"
    if len(opens) == len(OPENS):
        said[3] = "everything"
    print(f"{sys.argv[1]} writes {said[0]} also reads {said[1]} reaches {said[2]} opens {said[3]}")
    for wrong in never([folders[name] for name in writes]):
        print(wrong)


main()
