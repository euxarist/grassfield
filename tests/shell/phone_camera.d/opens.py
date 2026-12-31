#!/usr/bin/env python3
"""Stands for what opens a file (GRASSFIELD_OPEN_POLICY, ADR-0011) in tests/shell/phone_camera.sh: notes it in "opened"."""
import os
import sys

with open(os.environ["PHONE_FAKE"] + "/opened", "a") as out:
    out.write("\n".join(sys.argv[1:]) + "\n")
