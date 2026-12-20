#!/usr/bin/env python3
"""Checks that every header's #define guard matches its path.

Google style: src/twitch/auth.h is guarded by BOSON_SRC_TWITCH_AUTH_H_.
Run from the repository root; CI's format job runs it.
"""

import re
import subprocess
import sys


def expected_guard(path):
    return "BOSON_" + re.sub(r"[^A-Za-z0-9]", "_", path).upper() + "_"


def main():
    headers = subprocess.run(
        ["git", "ls-files", "*.h"], capture_output=True, text=True, check=True
    ).stdout.split()
    bad = 0
    for path in headers:
        guard = expected_guard(path)
        with open(path, encoding="utf-8") as f:
            text = f.read()
        lines = [line.strip() for line in text.splitlines()]
        if (
            f"#ifndef {guard}" not in lines
            or f"#define {guard}" not in lines
            or f"#endif  // {guard}" not in lines
        ):
            print(f"{path}: expected the guard {guard}")
            bad += 1
    if bad:
        sys.exit(1)
    print(f"{len(headers)} headers have the right guard")


if __name__ == "__main__":
    main()
