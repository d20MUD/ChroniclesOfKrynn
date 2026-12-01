#!/usr/bin/env python3
"""Test production destiny rules/persistence using disposable files and sanitizers."""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix="krynn-destiny-") as directory:
    executable = Path(directory) / "epic-destiny"
    flags = ["-std=gnu90", "-g", "-Wall", "-Wextra", "-Werror",
             "-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-fno-pie", "-no-pie",
             "-DLEGENDARY_TRANSACTION_TEST", "-I" + str(root / "src")]
    subprocess.run([os.environ.get("CC", "cc"), *flags,
                    *shlex.split(os.environ.get("DESTINY_TEST_CFLAGS", "")),
                    str(root / "src/epic_destiny.c"),
                    str(root / "src/epic_destiny_persistence.c"),
                    str(root / "tests/epic_destiny.c"), "-o", str(executable)], check=True)
    subprocess.run([str(executable), directory], check=True)
