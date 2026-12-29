#++
#
# Module Name:
#
#     Variants.py
#
# Abstract:
#
#     Rebuild all 35 original CommsPhone dictionaries and pages for each
#     of its two archived architectures. The layout and instructions are
#     shared. Only the original compiler stamps vary.
#
# Environment:
#
#     Python 3 and the common XBF codec, offline
#
#--

"""Reproduce the Phone app's ARM and x64 XBFs and compare both original PRI archives."""

import argparse
import base64
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET


HERE = Path(__file__).resolve().parent
RESEARCH = HERE.parents[3] / "CellManager/research"
THEMES = RESEARCH / "drafts/CommonThemes"
STAMPS = HERE / "Stamps.json"

sys.path.insert(0, str(RESEARCH / "tools/xbf"))

from Rebuild import check, digest, read, restore


ARCHIVE = Path("Lumia-backup/Archive/Phone/CommsPhone/work")
ORIGINALS = {
    "arm": ("orig/arm/resources.pri", "ee18b9d0bb70fd8043d7c82a72f978bdfecbd1f5d7a87097323a61bef0cfb476"),
    "x64": ("x64/resources.pri", "b96a9c6eb9987db3614fa8ecbcb7e7326badf6dee010ee800983766b55bc1df1"),
}


def open_images(cache):
    images = {}
    for arch, (filename, expected) in ORIGINALS.items():
        image = (cache / ARCHIVE / filename).read_bytes()
        check(digest(image) == expected, f"Unexpected {arch} PRI")
        images[arch] = image

    return images


def source(relative):
    if relative.parts[0] == "Microsoft.UI.Xaml":
        return THEMES

    return HERE


def record(cache):
    #
    # Recover names from MakePri's detailed dump and verify every offset in
    # both original resource maps. Save no page data or node streams here.
    #
    images = open_images(cache)
    prefix = "ms-resource://Microsoft.CommsPhone/Files/"
    resources = ET.parse(cache / ARCHIVE / "x64.pri.xml")
    inventory = {}

    for item in resources.iter("NamedResource"):
        uri = item.get("uri", "")
        if not uri.startswith(prefix) or not uri.lower().endswith(".xbf"):
            continue

        name = uri[len(prefix):]
        check(name not in inventory, f"Duplicate resource {name}")

        binary = base64.b64decode(item.findtext("Candidate/Base64Value"))
        check(images["x64"].count(binary) == 1, f"Ambiguous PRI entry {name}")

        offset = images["x64"].index(binary)
        entry = {"Offset": offset, "Length": len(binary)}
        path = Path(name)
        layout = read(source(path) / "compiler" / path.with_suffix(".xbf.json"))

        for arch, image in images.items():
            value = image[offset:offset + len(binary)]
            check(binary[:68] == value[:68] and binary[132:] == value[132:],
                  f"Different type table or node streams in {name}")
            check(path.parts[0] == "Microsoft.UI.Xaml" or binary[:101] == value[:101],
                  f"Different app page stamp prefix in {name}")

            details = {"Expected": digest(value)}
            stamp = value[68:132].hex().upper()
            if stamp != layout["SourceStamp"]:
                details["SourceStamp"] = stamp
            else:
                check(layout["Expected"] == details["Expected"], f"Different layout for {name}")

            entry[arch] = details

        inventory[name] = entry

    check(len(inventory) == 35, "Incomplete resource inventory")
    contents = json.dumps(inventory, ensure_ascii=False, sort_keys=True, indent=2) + "\n"
    if STAMPS.exists():
        check(STAMPS.read_text(encoding="utf-8") == contents, "Recorded compiler fields changed")
    else:
        STAMPS.write_bytes(contents.encode("utf-8"))


def manifest():
    entries = read(STAMPS)
    inventory = {path.relative_to(root).with_suffix(".xbf").as_posix()
                 for root in (HERE, THEMES) for path in root.rglob("*.xaml") if path.is_file()}

    check(len(entries) == 35 and set(entries) == inventory, "Different set of recovered XAML files")
    for arch, expected in (("arm", 22), ("x64", 12)):
        count = sum("SourceStamp" in item[arch] for item in entries.values())
        check(count == expected, f"Unexpected {arch} stamp count")

    return {Path(name): entry for name, entry in entries.items()}


def build(codec, work, entries):
    #
    # Trace the XAML once. The two targets share all compiled operations,
    # including the theme dictionaries' debug line data. Supply the original
    # architecture's source stamp as a typed field before assembly.
    #
    pages = work / "markup"
    trace = work / "trace"
    records = work / "records"
    output = work / "output"

    for relative in entries:
        markup = relative.with_suffix(".xaml")
        (pages / markup).parent.mkdir(exist_ok=True, parents=True)
        shutil.copyfile(source(relative) / markup, pages / markup)

    subprocess.run(["dotnet", codec, "trace", pages, trace], check=True)

    for relative, entry in entries.items():
        field = relative.with_suffix(".xbf.json")
        xml = pages / relative.with_suffix(".xaml")
        layout = read(source(relative) / "compiler" / field)
        typed, _ = restore(layout, read(trace / field), xml)

        for arch in ORIGINALS:
            record_path = records / arch / field
            record_path.parent.mkdir(exist_ok=True, parents=True)
            stamp = entry[arch].get("SourceStamp", layout["SourceStamp"])
            check(len(bytes.fromhex(stamp)) == 64, f"Invalid {arch} compiler stamp for {relative}")

            variant = dict(typed, SourceStamp=stamp)
            record_path.write_text(json.dumps(variant, ensure_ascii=False), encoding="utf-8")

    subprocess.run(["dotnet", codec, "assemble", records, output], check=True)
    return output


def verify(cache, output, entries):
    #
    # Consult the original archives only after the two targets are built.
    #
    images = open_images(cache)
    for arch, image in images.items():
        root = output / arch
        actual = {f.relative_to(root) for f in root.rglob("*.xbf") if f.is_file()}
        check(entries.keys() == actual, f"Incomplete {arch} output")
        total = 0

        for relative, entry in entries.items():
            compiled = (root / relative).read_bytes()
            offset = entry["Offset"]

            check(digest(compiled) == entry[arch]["Expected"], f"Unexpected {arch} binary for {relative}")
            check(compiled == image[offset:offset + entry["Length"]], f"{arch} PRI mismatch in {relative}")
            total += len(compiled)

        print(f"{arch} matched all {len(entries)} original XBFs, {total:,} bytes")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache", type=Path, default=Path("temp"))
    parser.add_argument("--record", action="store_true", help="Check stamp data against the original PRI dump")
    parser.add_argument("--codec", type=Path, help="Common XbfCodec.dll for a fresh build")
    parser.add_argument("--output", type=Path, help="Unused output folder for the two verified trees")
    parser.add_argument("--compare", type=Path, help="Existing two-architecture XBF output")
    args = parser.parse_args()

    if args.compare and args.codec:
        parser.error("Choose either --compare or --codec")
    if args.output and not args.codec:
        parser.error("--output requires --codec")
    if not (args.record or args.compare or args.codec):
        parser.error("Specify --record, --compare or --codec")

    if args.record:
        record(args.cache)

    entries = manifest()
    if args.compare:
        verify(args.cache, args.compare, entries)
    if args.codec:
        if args.output and args.output.exists():
            parser.error("Choose a new output directory")

        with tempfile.TemporaryDirectory(prefix="phone-xbf-") as work:
            output = build(args.codec, Path(work), entries)
            verify(args.cache, output, entries)
            if args.output:
                shutil.copytree(output, args.output)


if __name__ == "__main__":
    main()
