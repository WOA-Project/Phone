#++
#
# Module Name:
#
#     Recover.py
#
# Abstract:
#
#     Resolve Messaging XAML type names and attached properties from the
#     original XBF records. Check the names and connections used by the
#     native page classes before writing any recovered sources.
#
# Environment:
#
#     Python 3, offline. The package continues to use native/files.
#
#--

"""Recover and check the Messaging 4.1811.3181.0 XAML files."""

import argparse
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
import re
import struct
import sys
import xml.etree.ElementTree as ET


HERE = Path(__file__).resolve().parent
NATIVE = HERE.parent / "native/files"
sys.path.insert(0, str(HERE.parents[1] / "CommsPhone/recovered"))

from XamlFormat import prefixes, render, require


PRESENTATION = "http://schemas.microsoft.com/winfx/2006/xaml/presentation"
XAML = "{http://schemas.microsoft.com/winfx/2006/xaml}"
ROOT_TYPES = {31: "Application", 371: "ResourceDictionary", 491: "UserControl", 525: "Page"}
PRI_HASH = "6de8d072fa37314eb2c3c4ffd165ddfd5066ef2d7a57e3d01e4f7d4794a2ec4f"

#
# Stable Windows.UI.Xaml property indices used as setter or template
# binding operands. The target type does not own these properties.
#
ATTACHED = {
    6: "AutomationProperties.AccessibilityView",
    829: "Canvas.Top",
    1195: "ScrollViewer.BringIntoViewOnFocusChange",
    1201: "ScrollViewer.HorizontalScrollBarVisibility",
    1202: "ScrollViewer.HorizontalScrollMode",
    1205: "ScrollViewer.IsDeferredScrollingEnabled",
    1206: "ScrollViewer.IsHorizontalRailEnabled",
    1209: "ScrollViewer.IsVerticalRailEnabled",
    1221: "ScrollViewer.VerticalScrollBarVisibility",
    1222: "ScrollViewer.VerticalScrollMode",
    1228: "ScrollViewer.ZoomMode",
}

EXPECTED = {
    "Class": 43,
    "ConnectionId": 391,
    "Key": 524,
    "Load": 80,
    "Name": 748,
}


class Page:
    """Read the identity and connector records without the decompiler."""

    def __init__(self, path):
        data = path.read_bytes()
        magic, meta, body, major, minor = struct.unpack_from("<4s4I", data)
        require(magic == b"XBF\0" and (major, minor) == (2, 1), "Expected XBF 2.1")
        require(12 + meta + body == len(data), "XBF length mismatch")

        self.stamp = data[68:132]
        offsets = [12 + n for n in struct.unpack_from("<6Q", data, 20)]
        require(offsets == sorted(offsets) and 132 <= offsets[0] < offsets[-1] < 12 + meta,
                "Invalid metadata offsets")

        def integer(at):
            return struct.unpack_from("<I", data, at)[0]

        def string(at):
            end = at + 4 + integer(at) * 2
            require(end <= len(data), "String too large")
            return data[at + 4:end].decode("utf-16le"), end

        def table(at, columns):
            end = at + 4 + integer(at) * 4 * columns
            require(end <= len(data), "Table too large")
            return struct.iter_unpack(f"<{columns}I", data[at + 4:end])

        self.strings = []
        cursor = offsets[0] + 4
        for _ in range(integer(offsets[0])):
            value, cursor = string(cursor)
            require(data[cursor:cursor + 2] == b"\0\0", "Missing string terminator")
            self.strings.append(value)
            cursor += 2

        require(cursor == offsets[1], "String table crosses assembly table")
        spaces = [self.strings[name] for _, name in table(offsets[2], 2)]
        self.types = [(spaces[space], self.strings[name]) for _, space, name in table(offsets[3], 3)]
        declarations = [self.strings[index] for index, in table(offsets[5], 1)]

        body = 12 + meta
        start = body + 4 + integer(body) * 8
        self.streams = []

        for begin, end in table(body, 2):
            require(start + begin < start + end <= len(data), "Invalid node boundaries")
            self.streams.append(data[start + begin:start + end])

        #
        # A page may declare the same namespace under more than one alias.
        # Contract conditions are stored as instructions, outside this table.
        #
        cursor = start
        self.namespaces = {}

        while data[cursor] in (0x12, 0x03):
            index = struct.unpack_from("<H", data, cursor + 1)[0]
            prefix, cursor = string(cursor + 3)
            self.namespaces[prefix] = declarations[index]

        self.name = None
        if data[cursor] == 0x0B:
            self.name, cursor = string(cursor + 1)

        opcode, token = struct.unpack_from("<BH", data, cursor)
        require(opcode == 0x17, "Expected root initialization")

        if token & 0x8000:
            self.root = "{" + PRESENTATION + "}" + ROOT_TYPES[token & 0x7FFF]
        else:
            namespace, local = self.types[token]
            self.root = "{using:" + namespace + "}" + local

        #
        # In ContentList the root name comes before the class reference.
        #
        cursor += 3
        if data[cursor:cursor + 2] == b"\x0c\x04":
            cursor += 6
            if data[cursor:cursor + 2] == b"\x0d\x05":
                cursor += 4

            require(data[cursor:cursor + 2] == b"\x04\x05", "Expected class reference")
            self.name = self.strings[struct.unpack_from("<H", data, cursor + 2)[0]]

    def check(self, text):
        root = ET.fromstring(text)
        require(root.tag == self.root and root.get(XAML + "Class") == self.name, "Page class changed")

        declarations = prefixes(text)
        original = {key: value.partition("?")[0] for key, value in declarations.items()}
        require(original == self.namespaces, "Namespace changed")

        #
        # The app uses signed integer connector IDs and shared-string names.
        # IDs can be nonconsecutive. Do not generate IDs for unconnected nodes.
        #
        ids = Counter()
        names = Counter()
        for stream in self.streams:
            ids.update(str(int.from_bytes(item, "little"))
                       for item in re.findall(rb"\x0c\x04(.{4})", stream, re.DOTALL))
            names.update(self.strings[int.from_bytes(item, "little")]
                         for item in re.findall(rb"\x0d\x05(.{2})", stream, re.DOTALL))

        def values(name):
            return Counter(node.get(XAML + name) for node in root.iter() if XAML + name in node.attrib)

        require(values("Name") == names, "Names differ from the original XBF")
        require(values("ConnectionId") == ids, "Connection IDs differ from the original XBF")
        require(set(values("Key")) <= set(self.strings), "Unknown resource key")

        return Counter(key[len(XAML):] for node in root.iter() for key in node.attrib if key.startswith(XAML))


def check_records(text, root, page, model):
    #
    # Deferred templates can register keys both on the dictionary and on
    # the insertion operation. The same key can also occur under different
    # themes. Check the multiplicity without counting both records twice.
    #
    resources = Counter()
    inserted = Counter()
    deferred = Counter()
    conditions = Counter()
    lookups = Counter()

    connections = {int(node.get(XAML + "ConnectionId")): node.get(XAML + "Name")
                   for node in root.iter() if node.get(XAML + "ConnectionId")}

    for stream in model["Streams"]:
        items = stream["Instructions"]
        for index, op in enumerate(items):
            opcode = op["Opcode"]

            if opcode == "SetConnectionId":
                number = op["Constant"][1]
                require(number in connections, f"Missing connection {number}")

                if index + 1 < len(items) and items[index + 1]["Opcode"] == "SetName":
                    label = page.strings[items[index + 1]["Constant"][1]]
                    require(connections[number] == label, f"Wrong name at connection {number}")

            elif opcode == "SetCustomRuntimeData":
                runtime = op["Segment"]["RuntimeData"]
                for entry in runtime.get("Resources", []):
                    resources[page.strings[entry["Key"]["String"]]] += 1

                if runtime["Type"] == "DeferredElementV3":
                    name = page.strings[runtime["Name"]]
                    deferred[name, str(runtime["Realize"])] += 1

            elif opcode == "AddToDictionaryWithKey":
                inserted[page.strings[op["Constant"][1]]] += 1

            elif opcode in ("SetValueFromStaticResource", "SetValueFromThemeResource"):
                kind = opcode.removeprefix("SetValueFrom")
                lookups[kind, page.strings[op["Constant"][1]]] += 1

            elif opcode == "BeginConditionalScope":
                predicate = op["Predicate"]
                method = {0x8369: "IsApiContractNotPresent", 0x836A: "IsApiContractPresent"}
                contract = page.strings[predicate["Arguments"]]
                uri = PRESENTATION + "?" + method[predicate["Type"]] + "(" + contract + ")"
                conditions[uri] += 1

    expected = Counter(node.get(XAML + "Key") for node in root.iter() if node.get(XAML + "Key"))
    require(expected == (resources | inserted), "Dictionary entries changed")

    loads = Counter((node.get(XAML + "Name"), node.get(XAML + "Load"))
                    for node in root.iter() if node.get(XAML + "Load"))
    require(loads == deferred, "Deferred element changed")

    pairs = re.findall(r"\{(StaticResource|ThemeResource) ([^}]+)\}", text)
    require(Counter(pairs) == lookups, "Static or theme resource changed")

    predicates = Counter(key[1:key.index("}")] for node in root.iter() for key in node.attrib
                         if key.startswith("{" + PRESENTATION + "?"))
    require(predicates == conditions, "API contract guard changed")


def repair(text, page, model):
    require(bytes.fromhex(model["SourceStamp"]) == page.stamp, "Compiler field mismatch")
    require(model["Metadata"]["Strings"] == page.strings, "Wrong XBF string table")

    root = ET.fromstring(text)
    namespaces = prefixes(text)
    setters = Counter()
    bindings = Counter()
    targets = Counter()
    pictures = 0

    #
    # Only qualify references actually encoded as local types. PersonPicture
    # exists both in the inbox framework and in Microsoft.UI.Xaml.Controls.
    #
    instructions = [op for stream in model["Streams"] for op in stream["Instructions"]]

    for op in instructions:
        opcode = op["Opcode"]
        reference = op.get("TypeReference", 0x8000)

        if not reference & 0x8000:
            space, name = page.types[reference]
            if opcode == "SetValueTypeConvertedResolvedType":
                require(op["PropertyReference"] in (0x80F7, 0x8167), "Unexpected type operand")
                targets[space, name] += 1
            elif (space, name) == ("Microsoft.UI.Xaml.Controls", "PersonPicture"):
                require(opcode == "PushScopeCreateTypeBeginInit", "Unexpected PersonPicture record")
                pictures += 1

        if opcode == "SetValueFromTemplateBinding":
            bindings[op["SecondaryReference"]] += 1

        if opcode == "SetCustomRuntimeData":
            for setter in op["Segment"]["RuntimeData"].get("Setters", []):
                setters[setter["Property"]] += 1

    def prefix(space):
        match, = [name for name, uri in namespaces.items() if uri == "using:" + space]
        require(match, "A local type must have a namespace prefix")
        return match

    for (space, name), expected in targets.items():
        typed = [node for node in root.iter() if node.get("TargetType") == name]
        require(len(typed) == expected, f"Unexpected TargetType count for {name}")

        for node in typed:
            node.set("TargetType", f"{prefix(space)}:{name}")

    if pictures:
        count = 0
        for node in root.iter():
            if node.tag in ("{" + PRESENTATION + "}PersonPicture",
                            "{" + PRESENTATION + "}PersonPicture.Contact"):
                count += int(node.tag.endswith("}PersonPicture"))
                node.tag = "{using:Microsoft.UI.Xaml.Controls}" + node.tag.split("}", 1)[1]

        require(pictures == count, "Wrong number of local PersonPicture controls")

    #
    # A short name in a Setter or a TemplateBinding loses the declaring
    # owner of an attached property. Retain the original object and value.
    #
    for number, qualified in ATTACHED.items():
        token = 0x8000 | number
        if token not in setters and token not in bindings:
            continue

        short = qualified.split(".")[1]
        found = [node for node in root.iter() if node.get("Property") == short]
        require(len(found) == setters[token], f"Unexpected setter count for {short}")

        for node in found:
            node.set("Property", qualified)

        replacements = 0
        for node in root.iter():
            for key, value in node.attrib.items():
                if value == "{TemplateBinding " + short + "}":
                    node.set(key, "{TemplateBinding " + qualified + "}")
                    replacements += 1

        require(replacements == bindings[token], f"Unexpected binding count for {short}")

    result = render(root, namespaces)
    check_records(result, root, page, model)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--model", type=Path, help="Common Messaging decompiler output")
    parser.add_argument("--original", type=Path, help="Extracted Messaging cache directory")
    parser.add_argument("--compare", type=Path, help="Recompiled .xbf tree to check byte for byte")
    parser.add_argument("--write", action="store_true", help="Refresh these XAML files from --model")
    args = parser.parse_args()

    if args.write and args.model is None:
        parser.error("--write requires --model")

    if args.original:
        original = (args.original / "orig/resources.pri").read_bytes()
        require(sha256(original).hexdigest() == PRI_HASH, "Unexpected original Messaging PRI")

    outputs = {}
    totals = Counter()
    streams = 0
    files = sorted(NATIVE.rglob("*.xbf"))
    require(len(files) == 45, "Unexpected original XBF count")

    for file in files:
        relative = file.relative_to(NATIVE).with_suffix(".xaml")
        try:
            if args.original:
                require(file.read_bytes() in original, "Missing from original Messaging PRI")
                require((args.original / "xbf" / file.relative_to(NATIVE)).read_bytes() == file.read_bytes(),
                        "Original XBF path differs")

            if args.compare:
                rebuilt = args.compare / file.relative_to(NATIVE)
                require(rebuilt.read_bytes() == file.read_bytes(), "Recompiled XBF differs")

            page = Page(file)
            if args.model:
                source = (args.model / relative).read_text(encoding="utf-8-sig")
                model = json.loads((args.model / relative.with_suffix(".xbf.json")).read_text("utf-8-sig"))
                outputs[relative] = repair(source, page, model)

                if not args.write:
                    require(outputs[relative] == (HERE / relative).read_text(encoding="utf-8"),
                            "Regenerated XAML differs")
            else:
                outputs[relative] = (HERE / relative).read_text(encoding="utf-8")

            totals.update(page.check(outputs[relative]))
            streams += len(page.streams)

        except (ValueError, KeyError, IndexError, ET.ParseError, struct.error) as error:
            raise ValueError(f"{relative} -- {error}") from error

    require(streams == 343 and totals == EXPECTED, f"Unexpected page inventory {totals}")

    if args.write:
        for relative, text in outputs.items():
            output = HERE / relative
            output.parent.mkdir(exist_ok=True, parents=True)
            output.write_bytes(text.encode("utf-8"))

    require(set(outputs) == {path.relative_to(HERE) for path in HERE.rglob("*.xaml")},
            "Unexpected or missing XAML page")
    print(f"{len(files)} Messaging XAML files, {streams} original streams")
    print(", ".join(f"{count} x:{key}" for key, count in sorted(totals.items())))

    if args.compare:
        paths = {file.relative_to(args.compare) for file in args.compare.rglob("*.xbf")}
        require(paths == {file.relative_to(NATIVE) for file in files}, "Unexpected XBF paths")
        print(f"All {len(files)} original XBFs match byte for byte")


if __name__ == "__main__":
    main()
