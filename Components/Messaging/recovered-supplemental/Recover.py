#++
#
# Module Name:
#
#     Recover.py
#
# Abstract:
#
#     Read the two controls that shipped as individual files in the original
#     Messaging package. Verify each file against the original package block
#     map. Keep their XAML and compiler layouts outside the ARM64 package.
#
# Environment:
#
#     Python 3, offline
#
#--

"""Recheck the two loose Messaging XBFs and their readable XAML."""

import argparse
from base64 import b64decode
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
import sys
import xml.etree.ElementTree as ET


HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "recovered"))

from Recover import Page, repair, require


BLOCK_MAP = "e3cd7bc6404edd9133473f3c3e1cb4c6cce5e83d0ef992e5d6121ffc45128d5b"
CONTROLS = {
    Path("MessagingManagedCore/Controls/AnimatedSprite.xbf"):
        "b80c2fd22be4494583052ebb7fe9a5c38b4e1d58cd400e03173e4e7ee2392402",
    Path("Microsoft.Apps.Common.Utilities/Controls/FeedbackBanner.xbf"):
        "599410d29ea074dbbce89059267ec04adf843a19b26574f2c9ebefa362afb22e",
}


def check_package(original):
    block_map = (original / "AppxBlockMap.xml").read_bytes()
    require(sha256(block_map).hexdigest() == BLOCK_MAP, "Unexpected Messaging package revision")

    #
    # Both files are shorter than one APPX block. Verify the file path,
    # raw size and block digest before reading any object-writer records.
    #
    entries = ET.fromstring(block_map).findall("{*}File")
    files = {Path(row.get("Name").replace("\\", "/")): row for row in entries}
    require({path for path in files if path.suffix.lower() == ".xbf"} == CONTROLS.keys(),
            "Original package has a different set of loose controls")

    for path in CONTROLS:
        entry = files[path]
        block, = entry.findall("{*}Block")
        data = (original / path).read_bytes()

        require(len(data) == int(entry.get("Size")), f"Size mismatch in {path}")
        require(sha256(data).digest() == b64decode(block.get("Hash"), validate=True),
                f"Block mismatch in {path}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--original", type=Path, help="Messaging cache containing orig/")
    parser.add_argument("--model", type=Path, help="Supplemental decoder output")
    parser.add_argument("--compare", type=Path, help="Recompiled supplemental XBF tree")
    parser.add_argument("--write", action="store_true", help="Refresh these XAML files from --model")
    args = parser.parse_args()

    if args.write and args.model is None:
        parser.error("--write requires --model")

    original = args.original / "orig" if args.original else None
    if original:
        check_package(original)

    #
    # A comparison can run without the original archive. Both SHA-256
    # identities below are fixed by the independently checked block map.
    #
    if args.compare:
        files = {path.relative_to(args.compare) for path in args.compare.rglob("*.xbf")}
        require(files == CONTROLS.keys(), "Unexpected supplemental XBF paths")

    inputs = original or args.compare
    if not inputs:
        parser.error("Supply --original or --compare")

    totals = Counter()
    streams = 0
    outputs = {}

    for path, digest in CONTROLS.items():
        binary = inputs / path
        require(sha256(binary.read_bytes()).hexdigest() == digest, f"Unexpected control {path}")

        if args.compare:
            require((args.compare / path).read_bytes() == binary.read_bytes(),
                    f"Recompiled XBF differs from original {path}")

        relative = path.with_suffix(".xaml")
        page = Page(binary)
        if args.model:
            source = (args.model / relative).read_text(encoding="utf-8-sig")
            records = args.model / path.with_suffix(".xbf.json")
            model = json.loads(records.read_text(encoding="utf-8-sig"))
            outputs[relative] = repair(source, page, model)

            if not args.write:
                require(outputs[relative] == (HERE / relative).read_text(encoding="utf-8"),
                        f"Regenerated XAML differs in {relative}")
        else:
            outputs[relative] = (HERE / relative).read_text(encoding="utf-8")

        totals.update(page.check(outputs[relative]))
        streams += len(page.streams)

    require(streams == 11 and totals == {"Class": 2, "ConnectionId": 14, "Name": 38, "Load": 2, "Key": 6},
            "Unexpected supplemental page inventory")

    if args.write:
        for relative, text in outputs.items():
            output = HERE / relative
            output.parent.mkdir(exist_ok=True, parents=True)
            output.write_bytes(text.encode("utf-8"))

    require(set(outputs) == {path.relative_to(HERE) for path in HERE.rglob("*.xaml")},
            "Unexpected supplemental XAML paths")
    print("Two reference controls, 11 streams, 14 connections, 38 names, two deferred elements, six keys")

    if args.compare:
        print("Both rebuilt XBFs match the original package digests")


if __name__ == "__main__":
    main()
