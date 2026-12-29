#++
#
# Module Name:
#
#     cosaphone.py
#
# Abstract:
#
#     Verifies the phone and desktop COSA trees and their provisioning schemas.
#     Records the disposition of each settings group using source ordinals.
#
# Environment:
#
#     Offline analysis, Python 3
#
#--

"""Offline COSA recovery. The only serialized artifact is a value-free index."""

import argparse
from collections import Counter
from dataclasses import dataclass
import hashlib
import json
from pathlib import Path
import sys
import xml.etree.ElementTree as ET


#
# Verify the full input trees, including authoring XML. The index omits
# carrier names, values, selectors, filenames and per-file digests.
#

TREES = {
    "xph": "111f0486e50e89c950915ed5f11dec5c19172f2d898cab53f830746a66c577f9",
    "xmp": "5bc6a00acef7cbe7e694becbb970118e2083e33cab4f359881d7dd781b0a355b",
    "xds": "cbec56fdf9ea7471e620755846633e702c1f46b562aa44f653fda85607edc858",
}

SCHEMAS = {
    "Mobile": "e50162f13cc4992f6916396a3c8838bb11f3d9ef436dadb8385f91218c7abb9f",
    "ModernPC": "510445c17e547defe8583a6fcd42d7a4114d93d71bd921f6615c9ca36422e766",
    "18362": "7c3f69c9f34ffe8b8b4a7b0184bee3915c29d216d51298267acab232e190c46b",
    "18908": "4c4eb2ff9fc3a5d91b06d1a5567a61679fe3d85b579129ce32b4eca5d8aba2eb",
    "18912": "b81e6bdee5abde46fb7a5d2eb05cec7b706e1fcfa56b2c69734ced418aa446a0",
    "19041": "bc2d145a52b48b59707066916b32ddbc659625e3be692ccffda6ba1873d729ac",
    "25163": "a36c36a6a856162e1865e0ccdd719fe2c63f3425c7db613623c7e2d9c13df6a5",
    "29531": "5f5d821965c4aea86d75de3e5717b10dfcb49999788adf4c213183104f11cd50",
    "29558": "8a4eb181d468294a3be0f1f0fec01028dab4aec719a43f9ebe477ec1a64423f8",
}

#
# The original tree and row order alone do not identify which payloads were held.
#

INDEX_SHA256 = "d162c01801918c29a09f7fda424c731e8bf9cfd04ce7e1b01338bd6d477052d1"

MV = "Multivariant/0/"
PROV = MV + "Prov/"
MASTER = MV + "MasterDatastore.xml"
AUTHORING = MV + "customizations.xml"
SELECTED = "phone"


class Invalid(Exception):
    """Only fixed messages may be shown by the command line."""


def require(test, message):
    if not test:
        raise Invalid(message)


def fingerprint(files):
    h = hashlib.sha256()

    for path, data in sorted(files.items()):
        h.update(path.encode("utf-8") + b"\0" + len(data).to_bytes(8, "little") + data)

    return h.hexdigest()


def tree(folder, expected):
    files = {}

    for path in folder.rglob("*"):
        require(not path.is_symlink() and not path.is_junction(), "Linked input")

        if path.is_file():
            files[path.relative_to(folder).as_posix()] = path.read_bytes()

    require(fingerprint(files) == expected, "Missing or changed COSA tree")

    return files


def schema(folder, key):
    from mobileprovision import inventory

    edition = "Desktop" if key.isdigit() else key
    stem = "Microsoft-" + edition + "-Provisioning"
    files = {stem + s: (folder / (stem + s)).read_bytes() for s in (".dat", "-Sequence.dat")}
    require(fingerprint(files) == SCHEMAS[key], "Changed provisioning schema")

    records = inventory(folder / (stem + ".dat"))

    return {path.casefold(): rec for path, rec in records.items()}


def local(node):
    return node.tag.rsplit("}", 1)[-1]


def conditions(source):
    #
    # Target elements and the profiles or variants that refer to them occur
    # in different orders. Keep both ordinals and each distinct TargetState.
    #

    top = ET.fromstring(source)[-1][0]
    require(local(top) == "Customizations" and local(top[0]) == "Targets", "Missing targets")

    refs = {}

    for index, variant in enumerate(top[1:]):
        ref = variant[0]
        require(local(ref) == "TargetRefs" and len(ref) == 1, "Ambiguous target")

        key = ref[0].attrib["Id"]
        require(key not in refs, "Duplicate target reference")
        refs[key] = (index, local(variant))

    result = {}

    for i, target in enumerate(top[0]):
        key = target.attrib["Id"]
        variant, kind = refs.pop(key)

        for j, state in enumerate(target):
            signature = tuple(sorted((c.attrib["Name"], c.attrib["Value"]) for c in state))
            require(signature and signature not in result, "Ambiguous condition")
            result[signature] = ((i, j, variant), kind, key)

    require(not refs, "Dangling target reference")

    return result


@dataclass(repr=False)
class Event:
    name: str
    rows: list       # (payload, target, state, variant), in source order
    paths: list      # distinct payloads, numbered in first-reference order
    group_ids: list  # sequence key for each payload, without occurrence suffix
    lines: list      # byte slices of the original compiled selector file


def events(files):
    targets = conditions(files[AUTHORING])
    found = set()
    used = set()
    result = []

    for source in ET.fromstring(files[MASTER]):
        name = source.attrib["Name"]
        require(
            source.attrib["Path"] == "$(_prov)\\" + name + ".xml"
            and len(source[0]) == 1
            and source[0][0].attrib["Name"] == name,
            "Unexpected provisioning event",
        )

        data = files[PROV + name + ".xml"]
        lines = data.splitlines(keepends=True)
        root = ET.fromstring(data)
        require(len(lines) == len(root) + 3, "Unexpected selector layout")

        paths = {}
        group_ids = {}
        rows = []
        groups = set()

        for row, raw in zip(root, lines[2:-1]):
            require(ET.fromstring(raw).attrib == row.attrib and not len(row), "Split selector")

            group = row.attrib["SettingsGroup"]
            require(group not in groups and row.attrib["Type"] == "provxml", "Invalid group")
            groups.add(group)

            sig = tuple(
                sorted(
                    (k, v)
                    for k, v in row.items()
                    if k not in ("Data", "ProfileID", "SettingsGroup", "Type")
                )
            )
            require(sig in targets, "Unmatched selector")

            coord, kind, key = targets[sig]
            require(
                (
                    kind == "Profile"
                    and row.tag == "ProfileSet"
                    and row.get("ProfileID") == key
                )
                or (
                    kind == "Variant"
                    and row.tag == "ConfigurationSet"
                    and "ProfileID" not in row.attrib
                ),
                "Mismatched profile",
            )
            found.add(sig)

            prefix = "$(_prov)\\" + name + "\\"
            link = row.attrib["Data"]
            leaf = link.removeprefix(prefix)
            path = PROV + name + "/" + leaf

            #
            # Never open a path supplied in XML. Resolve against the verified map.
            #

            require(
                link.startswith(prefix)
                and not set(leaf).intersection("\\/:")
                and leaf.endswith(".provxml")
                and path in files,
                "Unresolved payload",
            )
            used.add(path)

            guid = group[:36].casefold()
            require(group_ids.setdefault(path, guid) == guid, "Ambiguous routing")
            rows.append((paths.setdefault(path, len(paths)), *coord))

        result.append(Event(name, rows, list(paths), list(group_ids.values()), lines))

    require(found == targets.keys(), "Unused source conditions")
    require(used == {p for p in files if p.endswith(".provxml")}, "Unreferenced payload")

    return result


def settings(node, path=()):
    for child in node:
        if child.tag == "characteristic":
            yield from settings(child, path + (child.attrib["type"].casefold(),))
        else:
            require(child.tag == "parm" and path and not len(child), "Unexpected WAP node")
            yield path, child.attrib["name"].casefold()


def mcsf(path, name):
    #
    # Compare dynamic names against the definition paths. Leave SIM placeholders,
    # numbered table entries and keyed names intact in the original WAP document.
    #

    keys = list(path[1:])

    for i in range(1, len(keys)):
        if keys[i - 1] in ("persimsettings", "perimsi"):
            keys[i] = "settings"
        elif keys[i - 1] == "entries" and "voicemailregistrationtable" in keys:
            keys[i] = "settingsforprovider"
        elif keys[i - 1] in ("pglist", "physicalproxies"):
            keys[i] = "logicalproxy" if keys[i - 1] == "pglist" else "physicalproxy"

    if "signalbarmappingtable" in keys or ("roamingtables" in keys and name.isdigit()):
        name = "value"

    name = {
        "providerregistration": "provider",
        "preenabledkeyboard": "keyboard",
        "dataconnectionstrings": "dataconnectionstring",
    }.get(keys[-1], name)

    return "/" + "/".join(keys + [name])


def destination(record):
    return (record.get("Registry") or {}).get("Path", "").casefold()


def sequences(inventory):
    return {
        entry["Guid"].casefold(): (path, entry["Level"])
        for path, record in inventory.items()
        for entry in record.get("Sequences", [])
    }


class Filter:
    def __init__(self, mobile, desktop, references):
        self.mobile = mobile
        self.groups = sequences(mobile)
        self.shared = set()
        self.destinations = set()
        self.csp = set()

        for inventory in desktop:
            self.shared.update(inventory)
            self.destinations.update(destination(r) for r in inventory.values())
            self.csp.update(
                r["Csp"]["Path"].casefold() for r in inventory.values() if r.get("Csp")
            )
            self.shared.update(
                self.groups[g][0] for g in sequences(inventory).keys() & self.groups.keys()
            )

        self.destinations.discard("")

        #
        # Desktop packages can also use a setting directly. Include these
        # references when deciding which groups the phone can keep.
        #

        for files in references:
            for event in events(files):
                for path in event.paths:
                    for branch, name in settings(ET.fromstring(files[path])):
                        if branch[0] == "mcsf":
                            self.shared.add(mcsf(branch, name))
                        if branch[0] == "cellconfigurations":
                            self.shared.add("/cellcore/perdevice/cellconfigurations")

    def wifi_calling(self, doc, expected):
        root = "/cellcore/perdevice/cellconfigurations"
        template = "cellconfigurations/~propertygroup~/~propertyname~"
        require(expected == root, "Wrong Wi-Fi calling sequence")

        if root in self.shared or template in self.csp:
            return "shared"

        if len(doc) != 1 or len(doc[0]) != 1 or doc[0][0].get("type") != "WifiCalling":
            return "unresolved"

        members = doc[0][0]
        fields = {
            "DefaultPreference": "integer",
            "ShowPreferences": "integer",
            "ShowToggle": "boolean",
        }

        if (
            len(members) != len(fields)
            or {n.get("name"): n.get("datatype") for n in members} != fields
        ):
            return "unresolved"

        for kind in set(fields.values()):
            key = root + "/propertygroups/propertynames/datatypes/" + kind + "data"
            definition = self.mobile[key]
            require(
                definition["Csp"]["Path"].casefold() == template
                and definition["Details"]["AtomicRoot"].casefold() == root
                and definition["Sequences"],
                "Missing Wi-Fi calling receiver",
            )

            if key in self.shared:
                return "shared"

        return SELECTED

    def classify(self, doc, expected):
        #
        # Each accepted 18362 payload is exactly one atomic settings group.
        # Never retain part of a group, even when only one member overlaps.
        #

        types = {c.attrib["type"].casefold() for c in doc}

        if types & {"cm_cellularentries", "cm_proxyentries", "cmpolicy", "cellularsettings"}:
            return "connection"

        if types == {"application"}:
            return (
                "mms_dependency"
                if all(
                    any(p.get("name") == "APPID" and p.get("value") == "w4" for p in app)
                    and any(p.get("name") == "TO-NAPID" for p in app)
                    for app in doc
                )
                else "unresolved"
            )

        if types == {"hotspot"}:
            return "shared"

        if types & {"securitypolicy", "policy", "supl"}:
            return "policy_or_trust"

        if types == {"cellconfigurations"}:
            return self.wifi_calling(doc, expected)

        if types != {"mcsf"}:
            return "unresolved"

        paths = {mcsf(branch, name) for branch, name in settings(doc)}
        if not paths or not paths <= self.mobile.keys():
            return "unresolved"

        if paths & self.shared or any(
            destination(self.mobile[p]) in self.destinations for p in paths
        ):
            return "shared"

        roots = set()

        for p in paths:
            r = self.mobile[p]
            detail = r.get("Details") or {}

            if not (
                detail.get("Atomic")
                and detail.get("AtomicRoot")
                and destination(r)
                and r.get("Sequences")
                and (r.get("Apply") or {}).get("ApplyPasses")
            ):
                return "unresolved"

            roots.add(detail["AtomicRoot"].casefold())

        if len(roots) != 1:
            return "unresolved"

        root = roots.pop()
        require(root == expected, "Sequence does not name this atomic root")

        if root in self.shared:
            return "shared_root"

        if root in ("/cellcore/perdevice/external", "/shell/systemtray", "/deviceinfo"):
            return "display_review"

        if any("apn" in p.rsplit("/", 1)[1] for p in paths):
            return "apn_ui"

        if root == "/calling/voicemailregistrationtable" or any(
            p.endswith(("/keydata", "/password", "/imsiauthenticationtoken", "/uaproftoken"))
            for p in paths
        ):
            return "sensitive"

        if root.endswith("/emergencyalertoptions"):
            return "alerts"

        if not root.startswith(("/calling/", "/cellcore/", "/messaging/")):
            return "other"

        return SELECTED


@dataclass(repr=False)
class Stage:
    files: dict
    events: list
    dispositions: list

    def index(self):
        return {
            "format": 1,
            "trees": TREES,
            "schemas": SCHEMAS,
            "events": [
                {"event": event.name, "rows": event.rows, "payloads": decisions}
                for event, decisions in zip(self.events, self.dispositions)
            ],
        }

    def encoded(self):
        return (json.dumps(self.index(), sort_keys=True, separators=(",", ":")) + "\n").encode()

    def verify(self):
        require(len(self.events) == len(self.dispositions) == 2, "Incomplete stage")

        require(
            fingerprint(self.files) == TREES["xph"]
            and events(self.files) == self.events,
            "Filtered or reordered source cannot determine eligibility",
        )

        require(
            hashlib.sha256(self.encoded()).hexdigest() == INDEX_SHA256,
            "Changed COSA decisions",
        )

    def selected(self):
        """In memory only. Do not log, serialize or install the returned data."""

        self.verify()
        result = {MASTER: self.files[MASTER]}

        for event, decisions in zip(self.events, self.dispositions):
            keep = [d[0] == SELECTED for d in decisions]
            lines = event.lines
            selected = [raw for row, raw in zip(event.rows, lines[2:-1]) if keep[row[0]]]

            require(selected, "Empty event would require new routing")
            result[PROV + event.name + ".xml"] = b"".join(lines[:2] + selected + lines[-1:])

            for path, chosen in zip(event.paths, keep):
                if chosen:
                    result[path] = self.files[path]

        return result

    def report(self):
        totals = Counter()

        for event, decisions in zip(self.events, self.dispositions):
            refs = Counter(row[0] for row in event.rows)

            for i, (reason, count, level) in enumerate(decisions):
                totals[reason, "payloads"] += 1
                totals[reason, "parameters"] += count
                totals[reason, "rows"] += refs[i]

            print(
                event.name, "rows", len(event.rows), "selected",
                sum(refs[i] for i, d in enumerate(decisions) if d[0] == SELECTED),
            )

        print("disposition payloads parameters rows")

        for reason in sorted({k for k, _ in totals}):
            print(reason, *(totals[reason, k] for k in ("payloads", "parameters", "rows")))


def recover(root, desktop):
    sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "research/tools"))

    try:
        mobile = schema(root / "18362/MainOS/Windows/Provisioning", "Mobile")
        comparisons = [schema(root / "19041/MainOS/Windows/Provisioning", "ModernPC")]
        comparisons.extend(schema(desktop / b, b) for b in SCHEMAS if b.isdigit())
    finally:
        sys.path.pop(0)

    rule = Filter(mobile, comparisons, (tree(root / t, TREES[t]) for t in ("xmp", "xds")))
    files = tree(root / "xph", TREES["xph"])
    sources = events(files)

    dispositions = []

    for source in sources:
        decisions = []

        for path, guid in zip(source.paths, source.group_ids):
            doc = ET.fromstring(files[path])
            require(guid in rule.groups, "No mobile sequence for group")

            root_path, level = rule.groups[guid]
            decisions.append(
                (rule.classify(doc, root_path), sum(1 for _ in doc.iter("parm")), level)
            )

        dispositions.append(decisions)

    stage = Stage(files, sources, dispositions)
    stage.selected()

    return stage


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path, help="and-data folder")
    parser.add_argument(
        "--desktop", type=Path, help="folder with per-build desktop provisioning hives"
    )

    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--stage", type=Path, help="create a new private-data-free JSON index")
    mode.add_argument("--check", type=Path, help="compare an index with fresh recovery")

    args = parser.parse_args(argv)
    desktop = args.desktop or args.root.parent / "mobileprovision"

    try:
        stage = recover(args.root, desktop)

        if args.check:
            require(args.check.read_bytes() == stage.encoded(), "Index differs from recovery")

        if args.stage:
            out = args.stage.resolve()
            require(
                out.suffix.lower() == ".json"
                and not any(out.is_relative_to(p.resolve()) for p in (args.root, desktop)),
                "Use a new JSON file outside the source folders",
            )

            with args.stage.open("xb") as stream:
                stream.write(stage.encoded())

        stage.report()
        return 0

    except Invalid as error:
        print(error, file=sys.stderr)
    except Exception:
        #
        # Filenames, XML snippets and parser diagnostics may expose source data.
        #

        print("Recovery failed. Check source files, tools and output path.", file=sys.stderr)

    return 1


if __name__ == "__main__":
    sys.exit(main())
