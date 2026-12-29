#++
#
# Module Name:
#
#     registryplan.py
#
# Abstract:
#
#     Maps phone provisioning groups to their destination templates.
#     Checks for conflicting updates across simulated SIMs.
#
# Environment:
#
#     Offline analysis, Python 3
#
#--

"""Resolve MCSF destinations in the verified phone package. Private ordinal simulation only.

There is no registry adapter. No carrier value or SIM identifier enters the simulation.
"""

from collections import Counter
from dataclasses import dataclass
import re
import xml.etree.ElementTree as ET

from cosaphone import SELECTED, destination, mcsf, require, settings
from targeting import plans


@dataclass(frozen=True)
class Group:
    source: tuple          # (event name, original payload ordinal)
    scope: str             # machine, imsi, iccid or csp
    entries: tuple         # (case-folded destination template, source type)
    hold: str = ""
    canonical: tuple = ()  # first ordinal with the same destination, type and exact value


def group(source, doc, mobile, aliases):
    if len(doc) == 1 and doc[0].get("type") == "CellConfigurations":
        return Group(source, "csp", (), "receiver")

    roots, scopes, destinations = set(), set(), set()
    rows, canonical, reasons, tables = [], [], set(), Counter()

    for (branch, name), parm in zip(settings(doc), doc.iter("parm"), strict=True):
        require(branch[0] == "mcsf", "Unexpected receiver")

        key = mcsf(branch, name)
        record = mobile[key]
        details = record["Details"]
        roots.add(details["AtomicRoot"].casefold())
        require(details["Atomic"] and record["Sequences"], "Required atomic group missing")

        once = record["Apply"].get("AtFirstSIMDetectOnly", 0)
        require(once == (source[0] == "Uicc_RunOnce"), "Wrong detection event")

        #
        # The schema distinguishes a list from a single string by its registry
        # text type. Check both fields before interpreting the parameter.
        #

        kind = parm.get("datatype")
        types = {
            "boolean": (1, None),
            "integer": (2, None),
            "string": (3, None),
            "multiplestring": (3, 2),
        }

        require(
            kind in types
            and types[kind] == (details["Type"], record["Registry"].get("TextType")),
            "Kind differs from mobile definition",
        )

        text = parm.get("value")
        require(text is not None, "Missing parameter")

        if kind == "boolean":
            require(text in ("true", "false"), "Noncanonical flag")
        elif kind == "integer":
            require(
                re.fullmatch(r"[0-9]{1,10}", text)
                and int(text) <= 0xffffffff,
                "Integer outside DWORD",
            )
        elif kind == "multiplestring":
            require(
                text.endswith("\uf000\uf000")
                and all(text[:-2].split("\uf000")),
                "Unexpected list format",
            )

        if kind != "multiplestring":
            require("\uf000" not in text, "Unexpected list delimiter")

        path = destination(record)
        require(
            path.startswith("hkey_local_machine\\software\\microsoft\\")
            and "\\@" in path,
            "Unexpected registry root",
        )

        if path.endswith("\\@~serialnumber~"):
            parent = mobile[key.rsplit("/", 1)[0]]["Details"]
            require(
                parent.get("Type") == 8
                and parent.get("Key") == "SerialNumber"
                and name == f"{tables[key]:03d}"
                and len(name) == 3,
                "Discontinuous table",
            )

            tables[key] += 1
            path = path.replace("~serialnumber~", name)

            if "\\3gpp2roamingtables\\" in path:
                reasons.add("3gpp2")

        if branch[2] == "perimsi" or branch[2] == "persimsettings":
            scope = "iccid" if branch[1] == "messaging" else "imsi"
            require(
                branch[3] == "$(__" + scope + ")"
                and "\\~" + scope + "~\\" in path,
                "SIM placeholder mismatch",
            )
        else:
            scope = "machine"

        scopes.add(scope)
        template = path if scope == "machine" else path.replace("~" + scope + "~", "", 1)

        require(
            "~" not in template
            and path not in destinations,
            "Unresolved or duplicate destination",
        )

        #
        # Record the first occurrence of each distinct value. Later comparisons
        # use its source ordinal so the plan can discard the original text.
        #

        destinations.add(path)
        canonical.append(aliases.setdefault((path, kind, text), (source, len(rows), kind)))
        rows.append((path, kind))

    require(rows and len(roots) == len(scopes) == 1, "Mixed atomic scope")

    return Group(source, scopes.pop(), tuple(rows), "+".join(sorted(reasons)), tuple(canonical))


class Inventory:
    def __init__(self, stage, mobile):
        self.events = plans(stage)
        self.groups = {}
        self.edges = {}

        for event, decisions in zip(stage.events, stage.dispositions):
            aliases = {}

            for i, (path, decision) in enumerate(zip(event.paths, decisions, strict=True)):
                if decision[0] == SELECTED:
                    ref = (event.name, i)
                    item = group(ref, ET.fromstring(stage.files[path]), mobile, aliases)

                    require(
                        decision[2] == 1
                        and (item.scope == "csp" or len(item.entries) == decision[1]),
                        "Unexpected group size or sequence",
                    )

                    self.groups[ref] = item

            self.edges[event.name] = tuple((event.name, row[0]) for row in event.rows)

    def match(self, event, keys, one_time_done=None):
        """Keep all retained groups for review, including holds. Preserve first-reference order."""

        match = self.events[event].ordinary(keys, one_time_done)

        require(
            len(match.possible_targets) <= 1
            and match.targets == match.possible_targets,
            "Ambiguous or incomplete profile",
        )
        require(
            not self.events[event].retained.intersection(match.deferred),
            "Unresolved settings",
        )

        return tuple(
            self.groups[key]
            for key in dict.fromkeys(self.edges[event][i] for i in match.retained)
        )


class Simulation:
    """Atomic replacement of in-memory source references. The only handles are synthetic ordinals."""

    def __init__(self):
        self.references = {}
        self._undo = {}

    def prepare(self, batch, imsi=None, iccid=None):
        changes = {}

        for item in batch:
            require(item.entries and not item.hold, "Group requires further receiver checks")

            handle = {"machine": 0, "imsi": imsi, "iccid": iccid}[item.scope]
            require(type(handle) is int and 0 <= handle < 256, "Missing synthetic scope")

            for index, (path, kind) in enumerate(item.entries):
                key = item.scope, handle, path
                ref = item.canonical[index] if item.canonical else (item.source, index, kind)
                require(changes.setdefault(key, ref) == ref, "Conflicting groups in batch")

        return changes

    def replace(self, batch, imsi=None, iccid=None, fail_at=None):
        self.replace_all([(batch, imsi, iccid)], fail_at)

    def replace_all(self, requests, fail_at=None):
        """Replace the complete active set, so that global destinations are compared across SIMs."""

        changes = {}

        for batch, imsi, iccid in requests:
            for key, ref in self.prepare(batch, imsi, iccid).items():
                require(changes.setdefault(key, ref) == ref, "Conflicting SIM requests")

        original = self.references.copy()

        for key, installed in self._undo.items():
            require(original.get(key) == installed, "Concurrent change")
            del original[key]

        #
        # A receiver outside this simulation already owns any entry left here.
        # Avoid overriding it, even when its value would have matched.
        #

        require(not original.keys() & changes.keys(), "Preexisting destination")

        after = original.copy()

        for i, (key, ref) in enumerate(changes.items()):
            require(i != fail_at, "Simulated interruption")
            after[key] = ref

        self.references, self._undo = after, changes
