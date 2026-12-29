#++
#
# Module Name:
#
#     Run.py
#
# Abstract:
#
#     Build the Bluetooth MAP catalog and synthetic header tests in an
#     isolated directory using the x64 tools from the 16299 EWDK.
#
#--

"""Compile the offline MAP folder and type tests using a mounted 16299 EWDK."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ewdk", type=Path)
    parser.add_argument("--debug", action="store_true")
    args = parser.parse_args()

    files = args.ewdk.resolve() / "Program Files"
    vc = files / "Microsoft Visual Studio/2017/BuildTools/VC/Tools/MSVC/14.13.26128"
    tools = vc / "bin/Hostx64/x64"
    headers = files / "Windows Kits/10/Include/10.0.16299.0"
    libs = files / "Windows Kits/10/Lib/10.0.16299.0"

    env = os.environ.copy()
    env["PATH"] = str(tools) + os.pathsep + env["PATH"]
    env["INCLUDE"] = os.pathsep.join(map(str, (vc / "include", headers / "ucrt", headers / "shared")))
    env["LIB"] = os.pathsep.join(map(str, (vc / "lib/x64", libs / "ucrt/x64", libs / "um/x64")))

    here = Path(__file__).resolve().parent
    flags = ["/Od", "/MTd", "/D_DEBUG", "/RTC1"] if args.debug else ["/O2", "/MT"]

    with tempfile.TemporaryDirectory(prefix="map-catalog-") as work:
        image = Path(work) / "MapTests.exe"
        subprocess.run(
            [tools / "cl.exe", "/nologo", "/W4", "/WX", "/EHsc", "/std:c++17", *flags,
             here.parent / "MapCatalog.cpp", here / "MapTests.cpp", "/Fe:" + str(image)],
            env=env, cwd=work, check=True
        )
        subprocess.run([image], cwd=work, check=True, timeout=30)


if __name__ == "__main__":
    main()
