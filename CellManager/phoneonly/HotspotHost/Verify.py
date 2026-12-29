#++
#
# Module Name:
#
#     Verify.py
#
# Abstract:
#
#     Identify candidate ARM64 Wi-Fi offload plug-ins in extracted phone
#     packages. Inspect the 15254 feature manifest and cabinet directories
#     separately so a listed package cannot be mistaken for its payload.
#
# Environment:
#
#     Offline, Python 3 and pefile. No library is loaded or registered.
#
#--

"""Check the operator inputs for the original HotspotHost."""

import argparse
from collections import Counter
from dataclasses import dataclass
import mmap
from pathlib import Path, PureWindowsPath
import struct
import xml.etree.ElementTree as ET

import pefile


COMPONENT = Path(__file__).resolve().parent
MOBILE = Path("Lumia-backup/build/rs2/cabs/rs2.bin.arm64fre.WM.MC")
FEATURES = ("ATTWIFI", "WIFI_FEATURE_PACK")

HOST = "hotspothost.exe"
MANAGER = "wifinetworkmanager.dll"
METADATA = "hotspothostpackman.xml"
PROVISIONER = "mxipcold_hotspothost_02.provxml"
TRACKED = (HOST, MANAGER, METADATA, PROVISIONER)

ARM64 = 0xAA64
DLL = 0x2000
EXPORT_DIRECTORY = pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_EXPORT"]
ENTRY_POINTS = (b"HSPluginGetVersion", b"HSPluginInitPlugin")


@dataclass(frozen=True)
class Feature:
    name: str
    cabinet: str
    present: bool


def packages(manifest, cabinets):
    #
    # Only the MainOS feature identifier packages count. The later
    # publishing groups also mention these names, without a package path.
    #
    version = "10.0.15254.0"

    if manifest.get("OSVersion") != version:
        raise ValueError("Unexpected Phone feature manifest version")

    for name in FEATURES:
        matches = []

        for item in manifest.findall(".//{*}PackageFile"):
            if item.get("FeatureIdentifierPackage") != "true" or item.get("Partition") != "MainOS":
                continue

            ids = item.findall("./{*}FeatureIDs/{*}FeatureID")
            if any(entry.text == name for entry in ids):
                matches.append(item)

        if len(matches) != 1 or matches[0].get("Version") != version:
            raise ValueError(f"Expected one 15254 feature package for {name}")

        filename = matches[0].attrib["Name"]
        yield Feature(name, filename, filename.casefold() in cabinets)


def members(stream):
    #
    # coffFiles skips folder and optional header records. Read CFFILE
    # names only, without expanding any compressed payloads.
    #
    header = stream.read(36)

    if len(header) != 36 or header[:4] != b"MSCF":
        raise ValueError("Expected cabinet header")

    size = struct.unpack_from("<I", header, 8)[0]
    offset = struct.unpack_from("<I", header, 16)[0]
    count = struct.unpack_from("<H", header, 28)[0]

    stream.seek(0, 2)
    if not len(header) <= offset <= size <= stream.tell():
        raise ValueError("Invalid cabinet file directory")

    stream.seek(offset)

    for _ in range(count):
        if stream.tell() + 16 >= size:
            raise ValueError("Missing cabinet file record")

        record = stream.read(16)
        if len(record) != 16:
            raise ValueError("Truncated cabinet file record")

        attributes = struct.unpack_from("<H", record, 14)[0]
        name = bytearray()

        while stream.tell() < size:
            byte = stream.read(1)
            if not byte:
                raise ValueError("Truncated cabinet member name")

            if byte == b"\0":
                break

            name.extend(byte)
        else:
            raise ValueError("Unterminated cabinet member name")

        #
        # All tracked basenames are ASCII. Preserve the original bytes of
        # legacy names outside ASCII without presuming a local code page.
        #
        yield name.decode("utf-8" if attributes & 0x80 else "latin-1")


def inventory(root):
    manifest = ET.parse(root / "DeviceImaging/MicrosoftPhoneFM.xml").getroot()
    cabinets = {}
    evidence = {name: [] for name in TRACKED}
    total = 0

    for path in sorted(root.rglob("*.cab")):
        key = path.name.casefold()

        if key in cabinets:
            raise ValueError(f"Duplicate package basename {path.name}")

        cabinets[key] = path

        with path.open("rb") as stream:
            for member in members(stream):
                total += 1
                name = PureWindowsPath(member).name.casefold()

                if name in evidence:
                    evidence[name].append(path.name)

    return len(cabinets), total, tuple(packages(manifest, cabinets)), evidence


def classify(machine, characteristics, exports):
    #
    # A module can mention both functions in strings or its import table.
    # Only exact case-sensitive names in its export directory count.
    #
    found = {symbol.name for symbol in exports if symbol.address and symbol.name in ENTRY_POINTS}

    if not found:
        return "absent"

    if len(found) != len(ENTRY_POINTS):
        return "incomplete"

    if machine != ARM64 or not characteristics & DLL:
        return "wrong image type"

    if any(symbol.forwarder for symbol in exports if symbol.name in found):
        return "forwarded"

    return "candidate"


def inspect(path):
    if not path.stat().st_size:
        return "absent"

    with path.open("rb") as stream:
        with mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as data:
            if all(data.find(name + b"\0") < 0 for name in ENTRY_POINTS):
                return "absent"

            with pefile.PE(data=data, fast_load=True) as image:
                image.parse_data_directories(directories=[EXPORT_DIRECTORY])
                directory = getattr(image, "DIRECTORY_ENTRY_EXPORT", None)
                header = image.FILE_HEADER

                return classify(header.Machine, header.Characteristics,
                                directory.symbols if directory else ())


def candidates(root):
    if not root.is_dir():
        raise ValueError(f"Expected an extracted operator package directory at {root}")

    counts = Counter()

    for path in root.rglob("*.dll"):
        if not path.is_file():
            continue

        status = inspect(path)
        counts[status] += 1

        if status != "absent":
            print(status, path.relative_to(root))

    print(root.name, sum(counts.values()), "DLL paths", dict(counts))
    return counts


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cache", type=Path, help="root of the phone archive cache")
    parser.add_argument("--operators", type=Path, action="append", default=[],
                        help="also check an extracted operator tree, repeat for more trees")
    args = parser.parse_args()

    count, total, features, evidence = inventory(args.cache / MOBILE)
    print("15254", count, "cabinet directories,", total, "member names")

    for name, sources in evidence.items():
        print(name, *sources or ["missing"])

    for feature in features:
        print(feature.name, feature.cabinet, "present" if feature.present else "missing")

    for root in args.operators:
        candidates(root)

    print("Static inventory only. Operator registration and runtime compatibility are unverified.")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, ET.ParseError, pefile.PEFormatError) as error:
        raise SystemExit(f"Hotspot input check failed: {error}")
