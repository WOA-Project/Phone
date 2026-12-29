#++
#
# Module Name:
#
#     Recover.py
#
# Abstract:
#
#     Restore the component and property names of the Phone app from the
#     XBF 2.1 type tables. Check the original classes and connector IDs
#     before writing readable XAML from the common decompiler's output.
#
# Environment:
#
#     Python 3, offline. The package continues to use native/files.
#
#--

"""Recover and check the Phone application's XAML without changing package inputs."""

import argparse
from collections import Counter
import json
from pathlib import Path
import struct
import xml.etree.ElementTree as ET

from XamlFormat import prefixes, render, require


HERE = Path(__file__).resolve().parent
NATIVE = HERE.parent / "native/files"
PRESENTATION = "http://schemas.microsoft.com/winfx/2006/xaml/presentation"
XAML = "http://schemas.microsoft.com/winfx/2006/xaml"
ROOT_TYPES = {31: "Application", 371: "ResourceDictionary", 491: "UserControl"}
EXPECTED = {"Class": 18, "ConnectionId": 252, "Name": 336, "Uid": 117, "Key": 349,
            "DeferLoadStrategy": 10}


def xaml(name):
    return "{" + XAML + "}" + name


def short_name(tag):
    return tag.rsplit("}", 1)[-1]


class Page:
    """The metadata needed to check the decompiler against the original file."""

    def __init__(self, path):
        self.data = path.read_bytes()
        signature, meta, body, major, minor = struct.unpack_from("<4s4I", self.data)

        require(signature == b"XBF\0" and (major, minor) == (2, 1), "Expected XBF 2.1")
        require(12 + meta + body == len(self.data), "Incorrect section sizes")

        offsets = [12 + n for n in struct.unpack_from("<6Q", self.data, 20)]
        require(offsets == sorted(offsets) and 132 <= offsets[0] < offsets[-1] < 12 + meta,
                "Invalid metadata offsets")

        self.strings = []
        cursor = offsets[0] + 4
        for _ in range(self.integer(offsets[0])):
            value, cursor = self.string(cursor)
            require(self.data[cursor:cursor + 2] == b"\0\0", "Missing string terminator")
            self.strings.append(value)
            cursor += 2

        require(cursor == offsets[1], "String table extends into assembly table")

        namespaces = [self.strings[name] for _, name in self.table(offsets[2], 2)]
        self.types = [(namespaces[space], self.strings[name])
                      for _, space, name in self.table(offsets[3], 3)]
        self.members = [(self.types[owner], self.strings[name])
                        for _, owner, name in self.table(offsets[4], 3)]

        count = self.integer(12 + meta)
        base = 16 + meta + count * 8
        self.streams = []

        for start, end in self.table(12 + meta, 2):
            require(base + start < base + end <= len(self.data), "Invalid node stream")
            self.streams.append(self.data[base + start:base + end])

        self.root, self.name = self.read_root(base)

    def integer(self, offset):
        return struct.unpack_from("<I", self.data, offset)[0]

    def string(self, offset):
        start = offset + 4
        end = start + 2 * self.integer(offset)
        require(end <= len(self.data), "String exceeds file")
        return self.data[start:end].decode("utf-16le"), end

    def table(self, offset, width):
        start = offset + 4
        end = start + self.integer(offset) * width * 4
        require(end <= len(self.data), "Table exceeds file")
        return struct.iter_unpack(f"<{width}I", self.data[start:end])

    def read_root(self, cursor):
        #
        # A root with no connector serializes its class as a literal before
        # construction. With a connector, the class follows its numeric ID
        # and refers to the shared string table.
        #
        while self.data[cursor] in (0x12, 0x03):
            _, cursor = self.string(cursor + 3)

        name = None
        if self.data[cursor] == 0x0B:
            name, cursor = self.string(cursor + 1)

        opcode, token = struct.unpack_from("<BH", self.data, cursor)
        require(opcode == 0x17, "Expected root initialization")

        if token & 0x8000:
            root = "{" + PRESENTATION + "}" + ROOT_TYPES[token & 0x7FFF]
        else:
            namespace, local = self.types[token]
            root = "{using:" + namespace + "}" + local

        cursor += 3
        if self.data[cursor:cursor + 2] == b"\x0c\x04":
            cursor += 6
            require(self.data[cursor:cursor + 2] == b"\x04\x05", "Expected class reference")
            name = self.strings[struct.unpack_from("<H", self.data, cursor + 2)[0]]

        return root, name


def target_types(text, page):
    #
    # Static type values have no prefix after the common conversion. Resolve
    # each non-platform class to its original using declaration in this file.
    #
    declarations = prefixes(text)
    for namespace, name in page.types:
        if namespace.startswith("Windows."):
            continue

        target = f'TargetType="{name}"'
        if target in text:
            prefix, = [p for p, uri in declarations.items() if uri == "using:" + namespace]
            require(prefix, f"Missing prefix for {name}")
            text = text.replace(target, f'TargetType="{prefix}:{name}"')

    return text


def convert_extensions(parent):
    #
    # A markup extension serialized through an object-valued member needs
    # its actual member name and argument in XAML attribute syntax.
    #
    for child in list(parent):
        member = short_name(child.tag)

        if member == "TemplateBinding":
            require(short_name(parent.tag) == "ContentControl", "Unexpected content binding")
            name = "Content"
            expression = "{TemplateBinding " + child.attrib["Property"] + "}"
        elif "." in member and len(child) == 1:
            name = member.split(".")[-1]
            extension = short_name(child[0].tag)

            if extension == "TemplateBinding":
                expression = "{TemplateBinding " + child[0].attrib["Property"] + "}"
            elif extension == "NullExtension":
                expression = "{x:Null}"
            else:
                convert_extensions(child)
                continue
        else:
            convert_extensions(child)
            continue

        require(name not in parent.attrib and not child.attrib.get(xaml("ConnectionId")),
                f"Repeated or connected member {name}")
        parent.set(name, expression)
        parent.remove(child)


def repair(text, page):
    text = target_types(text, page)
    declarations = prefixes(text)
    root = ET.fromstring(text)

    if page.name == "CallsApp.App":
        #
        # Application.Resources is property 73. The nested control dictionary
        # changes the default XML namespace only for that one object.
        #
        require(page.streams[0].endswith(b"\x07\x49\x80\x21"), "Application.Resources missing")
        require(page.types == [("Microsoft.UI.Xaml.Controls", "DEPControlsThemeResources")],
                "Unknown application dictionary")

        dictionary, = root
        root.remove(dictionary)
        resources = ET.SubElement(root, "{" + PRESENTATION + "}Application.Resources")
        resources.append(dictionary)

        component, = dictionary.iter("{" + PRESENTATION + "}DEPControlsThemeResources")
        component.set("xmlns", "using:Microsoft.UI.Xaml.Controls")

    for item in root.iter():
        if short_name(item.tag) == "Setter" and item.get("Property") == "AccessibilityView":
            item.set("Property", "AutomationProperties.AccessibilityView")

    convert_extensions(root)
    return render(root, declarations)


def validate(text, page):
    root = ET.fromstring(text)
    declarations = prefixes(text)
    counts = Counter()
    connections = []

    require(root.tag == page.root, "Different root type")
    require(root.get(xaml("Class")) == page.name, "Different class")

    #
    # Check every local type, including type-valued TargetType references.
    # Known platform types also have non-stable entries in several files.
    #
    types = set()
    members = set()
    for element in root.iter():
        tag = short_name(element.tag)
        if element.tag.startswith("{using:"):
            uri, local = element.tag[7:].split("}", 1)
            types.add((uri, local.split(".", 1)[0]))

        if "TargetType" in element.attrib:
            prefix, _, name = element.attrib["TargetType"].rpartition(":")
            uri = declarations[prefix]

            if uri.startswith("using:"):
                types.add((uri[6:], name))
            else:
                require(not any(local == name and not ns.startswith("Windows.")
                                for ns, local in page.types), f"Unqualified {name}")

        if "." in tag:
            members.add(tag.split(".")[-1])

        for key, value in element.attrib.items():
            members.add(short_name(key).split(".")[-1])

            if key == "Property":
                members.add(value.split(".")[-1])
            elif value.startswith("{TemplateBinding "):
                members.add(value[len("{TemplateBinding "):-1])

            if key.startswith("{" + XAML + "}"):
                directive = short_name(key)
                counts[directive] += 1

                if directive == "ConnectionId":
                    connections.append(int(value))
                elif directive in ("Class", "Name", "Uid", "Key"):
                    require(value.encode("utf-16le") in page.data, f"Missing x:{directive} value {value}")

    require(types == {(ns, name) for ns, name in page.types if not ns.startswith("Windows.")},
            "Local type declarations differ")

    for _, name in page.members:
        require(name in members, f"Missing member {name}")

    #
    # Each Connect call in these pages has an Int32 operand. The bounded
    # search is a check on the connector table, independent of the exporter.
    #
    ids = {i for i in range(1, 256)
           if any(struct.pack("<BBI", 12, 4, i) in stream for stream in page.streams)}
    require(len(connections) == len(set(connections)) and ids == set(connections),
            "Connector list differs")

    return counts


def check_records(text, page, records):
    #
    # A connection ID carries no method name. Match the complete inventory
    # against the decoded instructions without inventing event attributes.
    #
    root = ET.fromstring(text)
    strings = records["Metadata"]["Strings"]
    streams = records["Streams"]

    require(strings == page.strings and bytes.fromhex(records["SourceStamp"]) == page.data[68:132],
            "The typed records belong to another version")
    require([item["NodeLength"] for item in streams] == [len(data) for data in page.streams],
            "Different node stream sizes")

    fields = {
        "SetConnectionId": "ConnectionId",
        "SetName": "Name",
        "GetResourcePropertyBag": "Uid",
        "AddToDictionaryWithKey": "Key",
        "SetValueFromStaticResource": "StaticResource",
        "SetValueFromThemeResource": "ThemeResource",
    }

    expected = {field: Counter() for field in fields.values()}
    expected["DeferLoadStrategy"] = Counter()
    dictionary = Counter()

    for stream in streams:
        for item in stream["Instructions"]:
            opcode = item["Opcode"]
            if opcode in fields:
                kind, index = item["Constant"]
                require(kind in ("Signed", "SharedString", "UniqueString"), "Unexpected constant")

                value = strings[index] if kind == "SharedString" else str(index)
                expected[fields[opcode]][value] += 1

            data = item.get("Segment", {}).get("RuntimeData", {})
            if data.get("$type") == "Deferred":
                require(not data["Realize"], "Unexpected eager element")
                expected["DeferLoadStrategy"][strings[data["Name"]]] += 1
            elif data.get("$type") == "Dictionary":
                for resource in data["Resources"]:
                    if "String" in resource["Key"]:
                        dictionary[strings[resource["Key"]["String"]]] += 1

    #
    # The dictionary index and explicit insertions describe overlapping
    # sets of keys. Count repeated keys across themes, but count a key
    # present in both representations only once within its dictionary.
    #
    expected["Key"] |= dictionary
    observed = {field: Counter() for field in expected}

    for element in root.iter():
        for key in ("ConnectionId", "Name", "Uid", "Key"):
            if xaml(key) in element.attrib:
                observed[key][element.attrib[xaml(key)]] += 1

        if element.get(xaml("DeferLoadStrategy")) == "Lazy":
            observed["DeferLoadStrategy"][element.attrib[xaml("Name")]] += 1

        for value in element.attrib.values():
            for kind in ("StaticResource", "ThemeResource"):
                prefix = "{" + kind + " "
                if value.startswith(prefix) and value.endswith("}"):
                    observed[kind][value[len(prefix):-1]] += 1

    for key in expected:
        require(observed[key] == expected[key], f"{key} references differ from the XBF records")

    return Counter({key: sum(values.values()) for key, values in observed.items()})


def original_check(files, work):
    x64 = (work / "x64/resources.pri").read_bytes()
    arm = (work / "orig/arm/resources.pri").read_bytes()
    exact = 0

    for file in files:
        data = file.read_bytes()
        require(x64.count(data) == 1, f"Missing original x64 data for {file.name}")

        #
        # The two original architectures have the same tables and nodes.
        # Only the tail of the fixed-size compiler field differs in 22 files.
        #
        start = arm.find(data[:101])
        require(start >= 0 and arm[start + 132:start + len(data)] == data[132:],
                f"Different ARM XBF payload in {file.name}")
        exact += arm[start:start + len(data)] == data

    require(exact == 1, "The original ARM comparison changed")
    print(f"Original app resources checked. x64 exact {len(files)}, ARM exact {exact}, "
          f"ARM compiler field only {len(files) - exact}")


def compare_outputs(files, folder):
    #
    # Compare every byte, including the compiler field. A regenerated
    # document and an unchanged file in native/files are distinct inputs.
    #
    inputs = {path.relative_to(NATIVE): path for path in files}
    outputs = {path.relative_to(folder): path for path in folder.rglob("*.xbf")}
    require(inputs.keys() == outputs.keys(), "Different set of output files")

    changed = []
    for relative, original in inputs.items():
        target = outputs[relative]
        require(not original.samefile(target), "The output aliases an original file")
        before = original.read_bytes()
        after = target.read_bytes()

        if before != after:
            limit = min(len(before), len(after))
            offset = next((i for i in range(limit) if before[i] != after[i]), limit)
            changed.append(f"{relative} at 0x{offset:X}")

    print(f"Identical XBF files {len(files) - len(changed)} of {len(files)}")
    require(not changed, "Binary differences in " + ", ".join(changed))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--model", type=Path, help="Common CommsPhone decompiler output")
    parser.add_argument("--original", type=Path, help="Archived CommsPhone/work folder")
    parser.add_argument("--compare", type=Path, help="Independently assembled XBF output")
    parser.add_argument("--write", action="store_true", help="Refresh these XAML files from --model")
    args = parser.parse_args()

    if args.write and args.model is None:
        parser.error("--write requires --model")

    outputs = {}
    totals = Counter()
    references = Counter()
    streams = 0
    files = sorted(NATIVE.rglob("*.xbf"))
    require(len(files) == 23, "Expected the original 23 pages and dictionaries")

    if args.original:
        original_check(files, args.original)

    if args.compare:
        compare_outputs(files, args.compare)

    for file in files:
        relative = file.relative_to(NATIVE).with_suffix(".xaml")
        try:
            page = Page(file)
            if args.model:
                source = (args.model / relative).read_text(encoding="utf-8-sig")
                outputs[relative] = repair(source, page)
                records = json.loads((args.model / relative.with_suffix(".xbf.json")).read_bytes())
                references.update(check_records(outputs[relative], page, records))
            else:
                outputs[relative] = (HERE / relative).read_text(encoding="utf-8")

            if not args.write and args.model:
                require(outputs[relative] == (HERE / relative).read_text(encoding="utf-8"),
                        "Regenerated XAML differs")

            totals.update(validate(outputs[relative], page))
            streams += len(page.streams)
        except (ValueError, KeyError, IndexError, ET.ParseError, struct.error) as error:
            raise ValueError(f"{relative} -- {error}") from error

    require(streams == 204 and totals == EXPECTED, f"Unexpected page inventory {totals}")

    if args.model:
        require(references["StaticResource"] == 444 and references["ThemeResource"] == 252,
                "Unexpected resource reference counts")
        print("Matched typed records, including 444 StaticResource and 252 ThemeResource references")

    if args.write:
        for relative, text in outputs.items():
            output = HERE / relative
            output.parent.mkdir(exist_ok=True, parents=True)
            output.write_bytes(text.encode("utf-8"))

    require(set(outputs) == {path.relative_to(HERE) for path in HERE.rglob("*.xaml")},
            "Unexpected or missing XAML page")
    print(f"{len(files)} Phone XAML files, {streams} original streams")
    print(", ".join(f"{count} x:{key}" for key, count in sorted(totals.items())))


if __name__ == "__main__":
    main()
