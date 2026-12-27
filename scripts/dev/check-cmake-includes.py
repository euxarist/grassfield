#!/usr/bin/env python3
"""Every header of this repository that a CMake target's sources include is on that target's include path.

    check-cmake-includes.py REPOSITORY BUILD-DIR...     (scripts/dev/check-cmake.sh runs it after configuring)

Reads each build directory's compile_commands.json and follows the quoted includes from every source file, as the compiler does: beside the
including file first, then the include directories in their order. A name that is not found there but exists in the repository is an error:
the target would not compile (26 December 2026: the package did not build, a header had moved next to the apps and the stack helper's own
CMakeLists.txt did not look there; only makepkg reads that file). A name the repository does not have is generated or the system's: not
judged. Prints one line per error, exit 1. Python standard library.
"""
import json
import os
import re
import shlex
import sys

INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.M)


def includes(path, cache={}):
    if path not in cache:
        with open(path, encoding="utf-8", errors="replace") as f:
            cache[path] = INCLUDE.findall(f.read())
    return cache[path]


def directories(entry):
    args = entry.get("arguments") or shlex.split(entry["command"])
    out, i = [], 0
    while i < len(args):
        for flag in ("-iquote", "-isystem", "-I"):
            if args[i].startswith(flag):
                value = args[i][len(flag):]
                if not value:
                    i += 1
                    value = args[i]
                out.append(os.path.normpath(os.path.join(entry["directory"], value)))
                break
        i += 1
    return out


def main(argv):
    root = os.path.realpath(argv[0])
    known = {}
    for folder, names, files in os.walk(root):
        names[:] = [n for n in names if n not in (".git", ".dev", "build")]
        for name in files:
            if name.endswith((".h", ".hpp")):
                known.setdefault(name, os.path.join(folder, name))
    errors = set()
    sources = 0
    for build in argv[1:]:
        with open(os.path.join(build, "compile_commands.json"), encoding="utf-8") as f:
            for entry in json.load(f):
                source = os.path.normpath(os.path.join(entry["directory"], entry["file"]))
                if not source.startswith(root + os.sep) or source.startswith(os.path.realpath(build) + os.sep) or not os.path.isfile(source):
                    continue
                sources += 1
                path, seen, todo = directories(entry), {source}, [source]
                while todo:
                    current = todo.pop()
                    for name in includes(current):
                        found = next((p for p in (os.path.normpath(os.path.join(d, name)) for d in [os.path.dirname(current), *path])
                                      if os.path.isfile(p)), None)
                        if found is None:
                            if os.path.basename(name) in known:
                                errors.add(f"{os.path.basename(build)}: {os.path.relpath(source, root)} needs \"{name}\" ({os.path.relpath(known[os.path.basename(name)], root)}, "
                                           f"included by {os.path.relpath(current, root)}): not on the target's include path")
                        elif found.startswith(root + os.sep) and found not in seen:
                            seen.add(found)
                            todo.append(found)
    for line in sorted(errors):
        print("FAIL: " + line)
    print(f"check-cmake-includes: {sources} source files, {len(errors)} header(s) not found")
    return 1 if errors or not sources else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
