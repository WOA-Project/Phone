#++
#
# Module Name:
#
#     Peers.py
#
# Abstract:
#
#     Compare the decoded XBF peer types with the original PRI and the
#     ARM64 component loaders. Read the executables as data only.
#
# Environment:
#
#     Offline, Python 3, Capstone and pefile
#
#--

import argparse
import base64
import csv
import json
from pathlib import Path
import struct
import sys
from uuid import UUID
import xml.etree.ElementTree as ET

import capstone
import pefile


#
# Each entry lists the string thunk, URI helper, CreateUri caller,
# XAML helper and the ADRP instruction that references each original URI.
# Addresses are RVAs.
#

APPS = {
    "EmergencyDialerApp": (0x62330, 0x55FD8, 0x13A38, 0x5B5E8, {
        "GlyphButton": 0x4D8AC,
        "Keypad": 0x4E9EC,
        "KeypadButton": 0x509EC,
        "MainPage": 0x5158C,
    }),
    "SimSecUX": (0x52298, 0x32178, 0x39588, 0x40F88, {
        "Keypad": 0x2C00C,
        "KeypadButton": 0x2CF6C,
        "MainPage": 0x2E13C,
    }),
    "SimToolkit": (0x34A2C, 0x1E220, 0x1E650, 0x30BB8, {
        "MainPage": 0x2604C,
    }),
    "VisualVoicemailWizard": (0x30E7C, 0x24E78, 0x6A40, 0x2F480, {
        "VvmWizard": 0x220AC,
        "VvmWizardDone": 0x2292C,
        "VvmWizardFail": 0x22D6C,
    }),
}

ARM64 = capstone.Cs(capstone.CS_ARCH_ARM64, capstone.CS_MODE_ARM)


def require(condition, detail):
    if not condition:
        raise ValueError(detail)


def check_code(image, rva, *expected):
    data = image.get_data(rva, 4 * len(expected))
    code = [f"{op} {args}" for _, _, op, args in ARM64.disasm_lite(data, rva)]
    require(code == list(expected), f"Unexpected ARM64 at {rva:#x} {code}")


def literal(image, text):
    encoded = (text + "\0").encode("utf-16le")
    offset = image.__data__.find(encoded)
    require(offset >= 0, f"Missing literal {text}")
    return image.get_rva_from_offset(offset)


def check_iid(image, start, address, reg, offset, iid):
    require(image.get_dword_at_rva(address) == iid.time_low, str(iid))

    check_code(image, start,
               f"ldr w8, #{address:#x}",
               f"str w8, [{reg}, #{offset:#x}]",
               f"mov w9, #{iid.time_mid:#x}",
               f"mov w8, #{iid.time_hi_version:#x}",
               f"strh w9, [{reg}, #{offset + 4:#x}]",
               f"strh w8, [{reg}, #{offset + 6:#x}]")

    #
    # Capstone prints small immediate values in decimal.
    #

    for index in range(8, 16, 2):
        pair = [str(n) if n < 10 else hex(n) for n in iid.bytes[index:index + 2]]
        check_code(image, start + 24 + 8 * (index - 8),
                   f"mov w9, #{pair[0]}",
                   f"mov w8, #{pair[1]}",
                   f"strb w9, [{reg}, #{offset + index:#x}]",
                   f"strb w8, [{reg}, #{offset + index + 1:#x}]")


def check_loader(image, thunk, create, invoke, loader):
    image.parse_data_directories([pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_IMPORT"]])
    iat, = (item.address - image.OPTIONAL_HEADER.ImageBase
            for entry in image.DIRECTORY_ENTRY_IMPORT
            for item in entry.imports if item.name == b"WindowsCreateStringReference")

    check_code(image, thunk,
               f"adrp x16, #{iat & ~4095:#x}",
               f"ldr x16, [x16, #{iat & 4095:#x}]",
               "br x16")

    #
    # Check the constructed IID and the class passed to the factory helper.
    #

    check_iid(image, create + 0x24, create + 0x100, "x22", 0x18,
              UUID("44A9796F-723E-4FDF-A218-033E75B0C084"))

    name = literal(image, "Windows.Foundation.Uri")
    check_code(image, create + 0x7C,
               "mov x19, x1",
               f"adrp x8, #{name & ~4095:#x}",
               f"add x0, x8, #{name & 4095:#x}",
               "add x2, x22, #0x10",
               "add x1, x22, #0x18")

    check_code(image, create + 0x98,
               "ldr x0, [x22, #0x10]",
               "mov x1, x19",
               f"bl #{invoke:#x}")

    #
    # IUriRuntimeClassFactory::CreateUri at slot 6.
    #

    check_code(image, invoke + 0x28,
               "mov x21, x0",
               "mov x20, x1",
               "ldr x8, [x21]",
               "ldr x19, [x8, #0x30]")

    check_code(image, invoke + 0x48,
               "add x2, x23, #8",
               "mov x1, x20",
               "mov x0, x21",
               "blr x19")

    check_iid(image, loader + 0x28, loader + 0x120, "x24", 0x10,
              UUID("06499997-F7B4-45FE-B763-7577D1D3CB4A"))

    name = literal(image, "Windows.UI.Xaml.Application")
    check_code(image, loader + 0x80,
               "mov x21, x0",
               "mov x22, x1",
               f"adrp x8, #{name & ~4095:#x}",
               f"add x0, x8, #{name & 4095:#x}",
               "add x2, x24, #8",
               "add x1, x24, #0x10")

    #
    # IApplicationStatics::LoadComponentWithResourceLocation at slot 9.
    #

    check_code(image, loader + 0xA0,
               "ldr x20, [x24, #8]",
               "ldr x8, [x20]",
               "ldr x19, [x8, #0x48]")

    check_code(image, loader + 0xBC,
               "mov w3, #0",
               "mov x2, x22",
               "mov x1, x21",
               "mov x0, x20",
               "blr x19")


def check_uri(image, uri, site, thunk, create, loader):
    address = literal(image, uri)

    check_code(image, site,
               f"adrp x8, #{address & ~4095:#x}",
               f"add x0, x8, #{address & 4095:#x}",
               "add x3, x21, #0x28",
               "add x2, x21, #0x10",
               f"mov w1, #{len(uri):#x}",
               f"bl #{thunk:#x}",
               f"tbnz w0, #0x1f, #{site + 0x80:#x}",
               "ldr x1, [x21, #0x28]",
               f"bl #{create:#x}",
               "mov x20, x0",
               "str x20, [x21, #0x28]",
               "str x20, [x21]",
               "str xzr, [x21, #0x28]",
               "mov x1, x20",
               "mov x0, x19",
               f"bl #{loader:#x}")

    return address


def rows(native, dumps, app):
    thunk, create, invoke, loader, sites = APPS[app]
    authority = "SimSecUx" if app == "SimSecUX" else app
    folder = native / app
    exe, = folder.glob("*.exe")
    image = pefile.PE(data=exe.read_bytes(), fast_load=True)
    check_loader(image, thunk, create, invoke, loader)

    pri = (folder / "resources.pri").read_bytes()
    xml = ET.parse(dumps / (app + ".xml"))
    seen = set()

    for item in xml.iter("NamedResource"):
        name = item.get("uri").split("/")[-1]
        if not name.endswith(".xbf"):
            continue

        data = base64.b64decode(item.findtext("Candidate/Base64Value"))
        offset = pri.find(data)
        require(offset >= 0 and data.startswith(b"XBF\0"), name)

        filename = dumps / "model" / app / (name + ".json")
        model = json.loads(filename.read_text(encoding="utf-8-sig"))
        require(bytes.fromhex(model["SourceStamp"]) == data[68:132], name)

        instructions = [op for stream in model["Streams"] for op in stream["Instructions"]]
        peers = [op["Text"] for op in instructions if op["Opcode"] == "CheckPeerType"]
        count = sum(op["Opcode"] == "SetConnectionId" for op in instructions)
        page = Path(name).stem

        if not peers:
            require(not count and page not in sites, name)
            yield app, name, hex(offset), "", "", "", count, "", "", "", "", ""
            continue

        peer, = peers
        namespace, suffix = peer.rsplit(".", 1)
        require(suffix == page, name)
        opcode = struct.pack("<BI", 0x0B, len(peer)) + peer.encode("utf-16le")
        require(data.count(opcode) == 1, name)

        row = (app, name, hex(offset), hex(data.index(opcode)),
               peer, hex(literal(image, peer)), count)

        if page == "App":
            yield *row, "", "", "", "", ""
            continue

        factory = literal(image, f"{namespace}.__{page}ActivationFactory")
        uri = f"ms-appx://{authority}/{page}.xaml"
        site = sites[page]
        address = check_uri(image, uri, site, thunk, create, loader)
        seen.add(page)

        yield *row, hex(factory), uri, hex(address), hex(site), hex(loader)

    require(seen == set(sites), app)


def main():
    parser = argparse.ArgumentParser(description="Check ARM64 phone XAML peer names")
    parser.add_argument("native", type=Path)
    parser.add_argument("dumps", type=Path)
    args = parser.parse_args()

    records = sorted(row for app in APPS for row in rows(args.native, args.dumps, app))
    require(len(records) == 18, "Unexpected number of XBF entries")
    require(sum(bool(row[4]) for row in records) == 14, "Unexpected peer count")

    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow(("Component", "XBF", "PriOffset", "CheckPeerTypeOffset",
                     "Peer", "PeerRva", "ConnectionRecords", "FactoryNameRva",
                     "Uri", "UriRva", "UriReferenceRva", "LoadHelperRva"))
    writer.writerows(records)


if __name__ == "__main__":
    main()
