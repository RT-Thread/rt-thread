#!/usr/bin/env python3
# Copyright (c) 2006-2026, RT-Thread Development Team
# SPDX-License-Identifier: Apache-2.0

"""Run DMA recovery regressions on a host with Python 3 and a C99 compiler.

Usage: python3 examples/test/dma_recovery_test.py [-v]
Set CC to select the host compiler. No board configuration or hardware is needed.
The harness compiles functions extracted from the current driver sources, so it
exercises the implementation under review rather than a copy of that code.
"""

import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
PL330 = ROOT / "components/drivers/dma/dma-pl330.c"
CORE = ROOT / "components/drivers/dma/dma.c"


def extract_function(path, name):
    source = path.read_text(encoding="utf-8")
    match = re.search(
        r"^(?:static )?(?:rt_err_t|rt_uint32_t) " + re.escape(name) + r"\(",
        source,
        re.MULTILINE,
    )
    if match is None:
        raise ValueError(f"{path}: missing function {name}")
    opening = source.index("{", match.end())
    # Ignore braces in comments and literals while finding the function end.
    tokens = re.finditer(
        r'/\*[\s\S]*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[{}]',
        source[opening:],
    )
    depth = 0
    for token in tokens:
        if token[0] == "{":
            depth += 1
        elif token[0] == "}":
            depth -= 1
            if depth == 0:
                return source[match.start():opening + token.end()] + "\n"
    raise ValueError(f"{path}: unterminated function {name}")


class DmaRecoveryTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory(prefix="rt-dma-recovery-")
        cls.addClassCleanup(cls.temp.cleanup)
        directory = Path(cls.temp.name)
        source = PL330.read_text(encoding="utf-8")
        definitions = "\n".join(
            line for line in source.splitlines()
            if re.match(r"#define PL330_(REG_|CS_|CMD_DMAGO\b|CMD_DMAKILL\b|"
                        r"DBGSTATUS_BUSY\b|STOP_TIMEOUT_US\b)", line)
        )
        functions = "\n".join(
            extract_function(path, name)
            for path, names in (
                (PL330, ("pl330_chan_id", "pl330_wait_stopped",
                         "pl330_dma_start", "pl330_dma_stop")),
                (CORE, ("rt_dma_chan_start", "rt_dma_chan_stop")),
            )
            for name in names
        )
        (directory / "dma_recovery_source.h").write_text(
            definitions + "\n" + functions, encoding="utf-8"
        )
        cls.binary = directory / "dma_recovery_test"
        subprocess.run(
            shlex.split(os.environ.get("CC", "cc"))
            + ["-std=c99", "-Wall", "-Wextra", "-Werror", "-I", str(directory),
               str(Path(__file__).with_suffix(".c")), "-o", str(cls.binary)],
            check=True,
        )

    def run_case(self, case):
        subprocess.run([str(self.binary), case], check=True)

    def test_stop_after_preparation_error(self):
        self.run_case("prep-error")

    def test_fault_kill_and_reuse(self):
        self.run_case("fault-reuse")

    def test_kill_timeout(self):
        self.run_case("timeout")

    def test_wait_before_reuse(self):
        self.run_case("wait-reuse")


if __name__ == "__main__":
    unittest.main()
