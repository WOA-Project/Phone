#++
#
# Module Name:
#
#     Verify.py
#
# Abstract:
#
#     Recover the XAML embedded in the four phone experience packages.
#     Verify object identities and bindings from a fresh compilation, then
#     compare every reconstructed XBF with its original resource candidate.
#
# Environment:
#
#     Offline, Python 3 and XbfCodec
#
#--

"""Regenerate or verify the four original phone experience XAML trees."""

import argparse
from base64 import b64decode
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import xml.etree.ElementTree as ET


HERE = Path(__file__).resolve().parent
TOOLS = HERE.parents[3] / "CellManager/research/tools/xbf"
NATIVE = HERE.parent / "native"
sys.path.insert(0, str(TOOLS))
sys.path.insert(0, str(HERE.parents[1] / "Messaging/recovered"))

from Rebuild import table_names
from Recover import PRESENTATION, XAML, check_records
from XamlFormat import prefixes, render, require


#
# Original resources.pri digests, offsets, sizes and Files/ names from the
# detailed MakePri dumps. Keep package names separate from XAML namespaces.
#
PACKAGES = {
    "EmergencyDialerApp": (
        "b145de69d57584a5f737cbd3f9271e2150fe1902227f5f6e1cfcb5cc849a8b8f",
        (
            ( 2644, 3080, "MainPage.xbf"),
            ( 5724, 3108, "KeypadResources.xbf"),
            ( 8832, 1424, "KeypadButton.xbf"),
            (10256, 2803, "Keypad.xbf"),
            (13060, 1115, "GlyphButton.xbf"),
            (14176, 2690, "EmergencyDialerResources.xbf"),
            (16920,  410, "App.xbf"),
        ),
    ),
    "SimSecUX": (
        "1ebb65bd5052254c265bfbbeda09ec91345c01d80487e9cb4dd7816bc75c5ee8",
        (
            ( 3220, 1802, "MainPage.xbf"),
            ( 5040, 5135, "KeypadResources.xbf"),
            (10200, 1128, "KeypadButton.xbf"),
            (11348, 2779, "Keypad.xbf"),
            (14164,  504, "App.xbf"),
        ),
    ),
    "SimToolkit": (
        "fa1eb57dddc7d89bb8dbec56309a7a2906671f7c740d1e03d5c523c73f556ba5",
        (
            (1564, 2962, "MainPage.xbf"),
            (4568,  512, "App.xbf"),
        ),
    ),
    "VisualVoicemailWizard": (
        "97b561f46ac4b9c2db58b4c2ee0417fc4e286c29a2bc19695e2c9111fe79e4a8",
        (
            (2660, 2384, "VvmWizardFail.xbf"),
            (5044, 1893, "VvmWizardDone.xbf"),
            (6940, 2273, "VvmWizard.xbf"),
            (9240,  620, "App.xbf"),
        ),
    ),
}

ROOTS = {
     31: "Application",
    371: "ResourceDictionary",
    491: "UserControl",
    525: "Page",
    540: "Button",
}

DIALER = "WindowsInternal.ComposableShell.Experiences.Calling.EmergencyDialerApp"

#
# The new compiler resolves inherited Button properties against the local
# KeypadButton class. Compare those names against the stable WUX references.
#
BUTTON_PROPERTIES = {
    "Background":                 0x821D,
    "BorderBrush":                0x821E,
    "BorderThickness":            0x821F,
    "Padding":                    0x822D,
    "HorizontalContentAlignment": 0x8229,
    "VerticalContentAlignment":   0x8231,
    "Content":                    0x8340,
    "ContentTemplate":            0x8341,
    "Foreground":                 0x8228,
}


def extract(original):
    for package, (digest, pages) in PACKAGES.items():
        pri = (NATIVE / package / "resources.pri").read_bytes()
        require(sha256(pri).hexdigest() == digest, f"Unexpected PRI for {package}")
        offsets = {match.start() for match in re.finditer(rb"XBF\0", pri)}
        require(offsets == {offset for offset, _, _ in pages}, f"XBF inventory changed in {package}")

        folder = original / package
        folder.mkdir(parents=True)
        for offset, size, name in pages:
            (folder / name).write_bytes(pri[offset:offset + size])


def check_sdk(makepri, work, source, output):
    #
    # Verify the original URI and payload independently of the offset list.
    # Check localized member coverage against the separate en-US index.
    #
    members = 0

    for package, (_, pages) in PACKAGES.items():
        folder = NATIVE / package
        main = work / (package + ".xml")
        language = work / (package + ".en-US.xml")
        files = {name for _, _, name in pages}
        authority = f"ms-resource://{package}/"

        for pri, dump in ((folder / "resources.pri", main),
                          (folder / "pris/resources.en-US.pri", language)):
            subprocess.run([makepri, "dump", "/if", pri, "/of", dump, "/dt", "detailed"],
                           check=True, stdout=subprocess.DEVNULL)

        for entry in ET.parse(main).iter("NamedResource"):
            uri = entry.get("uri")
            if not uri.endswith(".xbf"):
                continue

            name = uri.removeprefix(authority + "Files/")
            require(name in files, f"Unexpected XBF candidate {uri}")
            files.remove(name)
            candidate, = entry.findall("Candidate")
            data = b64decode(candidate.findtext("Base64Value"))
            require(data == (output / package / name).read_bytes(), f"SDK mismatch in {uri}")

        require(not files, f"Missing XBF candidates in {package}")
        uids = {node.get(XAML + "Uid") for path in (source / package).glob("*.xaml")
                for node in ET.parse(path).iter() if XAML + "Uid" in node.attrib}
        localized = set()

        for entry in ET.parse(language).iter("NamedResource"):
            uri = entry.get("uri")
            if not uri.startswith(authority + "resources/"):
                continue

            name, _, member = uri[len(authority + "resources/"):].partition("/")
            uid = name if name in uids else "/Resources/" + name
            if uid not in uids:
                continue

            candidate, = entry.findall("Candidate")
            qualifier = candidate.find("QualifierSet/Qualifier[@name='Language']")
            require(member and qualifier is not None and qualifier.get("value") == "EN-US",
                    f"Unexpected member {uri}")
            localized.add(uid)
            members += 1

        #
        # SimSecUX retains the ten keypad UIDs. Its original en-US index
        # supplies no members for them. Do not copy the dialer's strings.
        #
        missing = set()
        if package == "SimSecUX":
            missing = {f"/Resources/KeypadButton_{digit}" for digit in range(10)}

        require(uids - localized == missing, f"Resource membership changed for {package}")

    require(members == 29, "Unexpected localized member count")
    print("Verified 18 SDK candidates and 29 localized properties in the original indexes")


def qualify(root, records, namespaces):
    #
    # Only the local control types have non-stable type references in these
    # streams. Retain the namespace both on elements and on TargetType values.
    #
    types = table_names(records["Metadata"])["Types"]
    created = Counter()
    targets = Counter()

    for stream in records["Streams"]:
        for op in stream["Instructions"]:
            reference = op.get("TypeReference", 0x8000)
            if reference & 0x8000:
                continue

            namespace, name = types[reference]
            uri = "using:" + namespace
            prefix, = [key for key, value in namespaces.items() if value == uri]

            if op["Opcode"] == "SetValueTypeConvertedResolvedType":
                require(op["PropertyReference"] in (0x80F7, 0x8167), "Unexpected target property")
                targets[name, prefix] += 1
            else:
                require(op["Opcode"] == "PushScopeCreateTypeBeginInit", "Unexpected local type")
                created["{" + uri + "}" + name] += 1

    for tag, count in created.items():
        require(len(list(root.iter(tag))) == count, f"Unexpected count for {tag}")

    for (name, prefix), count in targets.items():
        nodes = [node for node in root.iter() if node.get("TargetType") == name]
        require(len(nodes) == count, f"Unexpected target count for {name}")

        for node in nodes:
            node.set("TargetType", prefix + ":" + name)


def audit(records):
    #
    # The current compiler may reorder property assignments within one
    # element. Compare connected objects, binding sources and destinations
    # before applying the original compiler's instruction layout.
    #
    metadata = records["Metadata"]
    strings = metadata["Strings"]
    names = table_names(metadata)

    def property_id(token):
        if token & 0x8000:
            return token

        owner, member = names["Properties"][token]
        require(owner == (DIALER, "KeypadButton"), "Unexpected template owner")
        return BUTTON_PROPERTIES[member]

    result = Counter()

    for stream in records["Streams"]:
        stack = []
        items = stream["Instructions"]

        for index, op in enumerate(items):
            opcode = op["Opcode"]

            if "CreateType" in opcode:
                token = op["TypeReference"]
                kind = token if token & 0x8000 else names["Types"][token]
                stack.append([kind, {}])

            elif opcode == "EndInitPopScope":
                kind, values = stack.pop()
                if values:
                    result["Identity", kind, tuple(sorted(values.items()))] += 1

            elif opcode == "SetConnectionId":
                stack[-1][1]["ConnectionId"] = op["Constant"][1]

            elif opcode in ("SetName", "GetResourcePropertyBag"):
                stack[-1][1][opcode] = strings[op["Constant"][1]]

            elif opcode == "CheckPeerType":
                result["Class", op["Text"]] += 1

            elif opcode == "SetValueFromTemplateBinding":
                source = property_id(op["SecondaryReference"])
                result["Template", stack[-1][0], op["PropertyReference"], source] += 1

            #
            # A Binding in SimToolkit sets ElementName and Path on the
            # extension before assigning it to the target's MaxWidth.
            #
            if op.get("TypeReference") == 0x8234:
                name, path, end, target = items[index + 1:index + 5]
                require(end["Opcode"] == "EndInitPopScope" and
                        target["Opcode"] in ("SetValueFromMarkupExtension", "SetValue"),
                        "Unexpected binding")
                result["Binding", stack[-2][0], target["PropertyReference"],
                       name["PropertyReference"], strings[name["Constant"][1]],
                       path["PropertyReference"], strings[path["Constant"][1]]] += 1

        #
        # A deferred dictionary substream may leave its dictionary open.
        #
        require(stack in ([], [[0x8173, {}]]), "Unclosed element")

    return result


def recover(path, model):
    records = json.loads(model.with_suffix(".xbf.json").read_bytes())
    require(bytes.fromhex(records["SourceStamp"]) == path.read_bytes()[68:132], "Compiler field mismatch")

    raw = model.with_suffix(".xaml").read_text(encoding="utf-8-sig")
    namespaces = prefixes(raw)
    root = ET.fromstring(raw)
    token = next(op["TypeReference"] for op in records["Streams"][0]["Instructions"]
                 if "CreateType" in op["Opcode"])
    require(root.tag == "{" + PRESENTATION + "}" + ROOTS[token & 0x7FFF], "Wrong root type")

    qualify(root, records, namespaces)
    text = render(root, namespaces)
    page = SimpleNamespace(strings=records["Metadata"]["Strings"])
    check_records(text, root, page, records)

    counts = Counter(key[len(XAML):] for node in root.iter()
                     for key in node.attrib if key.startswith(XAML))
    return text, counts, records


def verify(args, work):
    codec = args.temp / "phonecheck/xbf/artifacts/bin/XbfCodec/release/XbfCodec.dll"
    original = work / "original"
    model = work / "model"
    source = work / "source"
    output = work / "output"
    trace = work / "trace"

    extract(original)
    subprocess.run(["dotnet", codec, "decode", original, model], check=True)

    files = sorted(path.relative_to(original) for path in original.rglob("*.xbf"))
    streams = 0
    totals = Counter()
    expected = {}

    for relative in files:
        text, counts, records = recover(original / relative, model / relative)
        totals.update(counts)
        streams += len(records["Streams"])
        expected[relative] = audit(records)

        markup = relative.with_suffix(".xaml")
        (source / markup).parent.mkdir(parents=True, exist_ok=True)
        if args.recover:
            (source / markup).write_text(text, encoding="utf-8")
        else:
            require((HERE / markup).read_text(encoding="utf-8") == text, f"Source changed in {markup}")
            shutil.copyfile(HERE / markup, source / markup)

    inventory = {"Class": 14, "ConnectionId": 91, "Key": 81, "Name": 51, "Uid": 39}
    require(len(files) == 18 and streams == 46 and totals == inventory, "Unexpected XAML inventory")

    subprocess.run(["dotnet", codec, "trace", source, trace], check=True)
    counts = Counter()

    for relative in files:
        records = json.loads((trace / relative.with_suffix(".xbf.json")).read_bytes())
        result = audit(records)
        require(result == expected[relative], f"Object or binding mismatch in {relative}")
        for key, count in result.items():
            counts[key[0]] += count

    require(counts == {"Identity": 115, "Class": 14, "Template": 19, "Binding": 3},
            "Unexpected object or binding count")

    #
    # Only the initial recording pass accepts the original streams as inputs.
    # A verification pass rebuilds exclusively from markup and typed layouts.
    #
    command = [sys.executable, "-B", TOOLS / "Rebuild.py", codec, source, output]
    if args.recover:
        command.extend(["--record", model, "--originals", original])
    else:
        pages = {path.relative_to(HERE).with_suffix(".xbf") for path in HERE.rglob("*.xaml")}
        require(pages == set(files), "Unexpected XAML files")
        shutil.copytree(HERE / "compiler", source / "compiler")

    subprocess.run(command, check=True)

    size = 0
    for relative in files:
        data = (original / relative).read_bytes()
        require((output / relative).read_bytes() == data, f"Byte mismatch in {relative}")
        size += len(data)

    if args.makepri:
        check_sdk(args.makepri, work, source, output)

    if args.loaders:
        result = subprocess.run([sys.executable, "-B", HERE / "Peers.py", NATIVE, work],
                                check=True, stdout=subprocess.PIPE, text=True)
        require(result.stdout == (HERE / "Peers.csv").read_text(encoding="utf-8"), "Loader evidence changed")
        print("Verified 14 peer names and 11 ARM64 LoadComponentWithResourceLocation call sites")

    if args.recover:
        shutil.copytree(source, args.recover)

    print(f"Verified {len(files)} XBFs, {streams} streams, 91 connections, 22 bindings and {size:,} bytes")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("temp", type=Path, help="Workspace temp directory")
    parser.add_argument("--makepri", type=Path, help="Check all eight indexes using this SDK MakePri.exe")
    parser.add_argument("--loaders", action="store_true", help="Check native loader evidence with --makepri")
    parser.add_argument("--recover", type=Path, help="Generate XAML and layouts in a new directory")
    args = parser.parse_args()
    require(not args.recover or not args.recover.exists(), "Use a new recovery directory")
    require(not args.loaders or args.makepri, "Specify --makepri when checking loaders")

    with tempfile.TemporaryDirectory(prefix="phone-xaml-") as directory:
        verify(args, Path(directory))


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, ET.ParseError, KeyError, subprocess.CalledProcessError) as error:
        raise SystemExit(f"Phone experience XAML verification failed. {error}")
