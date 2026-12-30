#!/usr/bin/env python3
"""Stands for grassfield-phone-camera (tests/shell/phone_camera.sh): says the lines that run.py appends to "say", notes how it was started in
"program", and ends when its input does."""
import os
import select
import sys
import time

fake = os.environ["PHONE_FAKE"]


def note(text):
    with open(f"{fake}/program", "a") as out:
        out.write(text + "\n")


note("start " + " ".join(sys.argv[1:]))
said = os.path.getsize(f"{fake}/say")
while True:
    if select.select([sys.stdin], [], [], 0.02)[0]:
        note("end")
        time.sleep(0.1)
        sys.exit(0)
    with open(f"{fake}/say") as lines:
        lines.seek(said)
        more = lines.read()
    if more.endswith("\n"):
        said += len(more.encode())
        sys.stdout.write(more)
        sys.stdout.flush()
        if '"ended"' in more:
            note("over")
            if '"stays"' in more:  # one that says it and goes on, whatever becomes of its input
                time.sleep(60)
            sys.exit(0)
