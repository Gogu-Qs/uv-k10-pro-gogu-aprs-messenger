#!/usr/bin/env python3
"""Host tests for the portable APRS core using the existing APRS RF model."""
from pathlib import Path
from tempfile import TemporaryDirectory
import os
import random
import struct
import subprocess
import sys

root = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(root / "App/apps/aprsrx/test"))
sys.dont_write_bytecode = True
from ax25 import build
from model_rx import sine_wave, channel

frames = [
    build("TA1ABC-7", info=":TA2XYZ-3 :Merhaba{A12"),
    build("TA1ABC-7", info=":TA2XYZ-2 :Not ours{A13"),
    build("TA0GAT-1", info="}TA3DEF-4>APRS,TCPIP,TA0GAT-1*::TA2XYZ-3 :Via iGate{B12"),
    build("TA4DIR-1", info="!3746.50N/03031.00E[Position"),
    build("TA4DIR-1", info=">Ready"),
]
bad = bytearray(build("TA4ERR-1", info=":TA2XYZ-3 :Bad FCS{404"))
bad[-1] ^= 1
frames.append(bytes(bad))
random.seed(4829)

with TemporaryDirectory() as temp:
    temp = Path(temp)
    flags = [os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
             "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
             *(["-no-pie"] if sys.platform.startswith("linux") else []),
             "-I", str(root / "App")]
    core = root / "App/app/aprs"
    for source, additions in [("test_core", ["aprs_log.c", "aprs_watch.c"]), ("test_samples", []), ("test_store", ["aprs_store.c", "aprs_log.c"])]:
        executable = temp / source
        subprocess.run([*flags, "-DAPRS_STORE_HOST_TEST", *(["-DENABLE_FEAT_F4HWN_FW_ASSETS"] if source == "test_samples" else []), str(Path(__file__).parent / (source + ".c")),
                        str(core / "aprs_core.c"), *[str(core / x) for x in additions],
                        str(root / "App/driver/crc.c"),
                        "-o", str(executable)], check=True)
        if source != "test_samples":
            subprocess.run([str(executable)], check=True)
        else:
            for mode in ("raw", "std"):
                samples = [v for frame in frames for v in channel(sine_wave(frame), mode=mode)]
                audio = struct.pack(f"<{len(samples)}H", *samples)
                print(f"Bell 202 synthesized audio mode={mode}", flush=True)
                subprocess.run([str(executable)], input=audio, check=True)
