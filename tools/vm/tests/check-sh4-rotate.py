#!/usr/bin/env python3
"""Check SH4 ROTL/ROTR results and their T bits as observed by MOVT."""

import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from rsp import RSP


# Four sequences, each loading a value, setting the opposite initial T,
# rotating, then copying T to a different register.
PROGRAM = bytes.fromhex(
    "e1fe 0008 4104 0229 "  # ROTL -2, T = 1
    "e302 0018 4304 0429 "  # ROTL  2, T = 0
    "e503 0008 4505 0629 "  # ROTR  3, T = 1
    "e702 0018 4705 0829 "  # ROTR  2, T = 0
    "affe 0009"             # halt point: bra $; nop
)
EXPECTED = (
    ("ROTL with outgoing 1", 0xFFFFFFFD, 1),
    ("ROTL with outgoing 0", 4, 0),
    ("ROTR with outgoing 1", 0x80000001, 1),
    ("ROTR with outgoing 0", 1, 0),
)


def run(qemu):
    with tempfile.TemporaryDirectory(prefix="cg50-rotate-") as directory:
        root = Path(directory)
        rom = root / "rotate.rom"
        rom.write_bytes(PROGRAM)
        endpoint = root / "gdb.sock"
        with (root / "qemu.log").open("w+") as log:
            process = subprocess.Popen(
                [
                    str(qemu.resolve()), "-M", "cg50", "-accel", "tcg", "-bios", str(rom),
                    "-display", "none", "-monitor", "none", "-serial", "none", "-S",
                    "-gdb", f"unix:{endpoint},server=on,wait=off",
                ],
                stdout=log,
                stderr=log,
            )
            gdb = None
            try:
                deadline = time.monotonic() + 10
                while not endpoint.exists():
                    if process.poll() is not None or time.monotonic() >= deadline:
                        log.seek(0)
                        raise RuntimeError(log.read())
                    time.sleep(0.02)
                gdb = RSP(endpoint)
                end = 0xA0000000 + len(PROGRAM) - 4
                if gdb.request(f"Z1,{end:x},2") != "OK":
                    raise RuntimeError("could not set the end-of-test breakpoint")
                if not gdb.resume(3).startswith(("S", "T")):
                    raise RuntimeError("SH4 test program did not stop")
                data = gdb.request("g")
                registers = [int(data[i : i + 8], 16) for i in range(0, len(data), 8)]
                if registers[16] != end:
                    raise RuntimeError(f"SH4 stopped at {registers[16]:08x}, expected {end:08x}")
                return registers[1:9]
            finally:
                if gdb is not None:
                    gdb.socket.close()
                if process.poll() is None:
                    process.terminate()
                process.wait(timeout=10)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qemu", type=Path, required=True)
    args = parser.parse_args()
    registers = run(args.qemu)
    checks = []
    for index, (name, value, flag) in enumerate(EXPECTED):
        actual_value, actual_flag = registers[2 * index : 2 * index + 2]
        checks.append({
            "case": name,
            "value": f"{actual_value:08x}", "T": actual_flag,
            "expected_value": f"{value:08x}", "expected_T": flag,
            "passed": (actual_value, actual_flag) == (value, flag),
        })
    print(json.dumps(checks, indent=2))
    return 0 if all(check["passed"] for check in checks) else 1


if __name__ == "__main__":
    sys.exit(main())
