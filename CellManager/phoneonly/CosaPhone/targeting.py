#++
#
# Module Name:
#
#     targeting.py
#
# Abstract:
#
#     Matches test SIM fields against the original COSA selector rows.
#     Keeps profile ranking separate from ordinary event matching.
#
# Environment:
#
#     Offline analysis, Python 3
#
#--

"""Read the complete, verified COSA selector before intersecting it with the offline phone index.

Inputs are in-memory test keys, not live SIMs. Results contain zero-based source ordinals only.
The picker ranks a single package. No UI, provisioning, logging or storage is provided here.
"""

from collections import defaultdict
from collections.abc import Mapping
from dataclasses import dataclass
import re
from types import MappingProxyType
import xml.etree.ElementTree as ET

from cosaphone import SELECTED, require


@dataclass(frozen=True)
class Candidates:
    #
    # Each entry identifies a target state and its original profile/variant.
    #

    exact: tuple
    fallback: tuple
    uncertain: tuple

    #
    # Global rows are ConfigurationSet, separate from the profile picker.
    #

    configurations: tuple
    deferred: tuple


@dataclass(frozen=True)
class Picker:
    #
    # Equal ranks are unordered. A saved name or the sole candidate can resolve a choice.
    #

    groups: tuple
    status: str
    selected: tuple | None = None


@dataclass(frozen=True)
class Plan:
    #
    # Row numbers refer to the unfiltered event. Keep source order and duplicates.
    # These are observations, never a choice or permission to apply a profile.
    #

    matched: tuple
    retained: tuple
    deferred: tuple
    suppressed: bool = False
    targets: tuple = ()
    possible_targets: tuple = ()


def fold(value):
    #
    # All fields used by these selectors are ASCII. Avoid expanding non-ASCII names
    # via Unicode casefold and accidentally binding one name to another.
    #

    require(
        isinstance(value, str)
        and value.isascii()
        and "\0" not in value,
        "Unsupported comparison text",
    )

    return value.lower()


def normalize(source):
    keys = {fold(k): v for k, v in source.items()}
    require(len(keys) == len(source), "Duplicate key")

    for k in ("mcc", "mnc"):
        require(
            isinstance(keys.get(k), str)
            and keys[k].isascii()
            and keys[k].isdigit()
            and len(keys[k]) in ((3,) if k == "mcc" else (2, 3)),
            "Invalid network pair",
        )

    for k, v in keys.items():
        require(
            k in ("mcc", "mnc", "spn", "pnn", "gid1", "esim_prov", "imsi", "uiname"),
            "Unrecognized test key",
        )

        if v is not None:
            fold(v)

    if keys.get("imsi") is not None:
        require(re.fullmatch(r"[0-9]{15}", keys["imsi"]), "Unsupported test identifier")

    if keys.get("esim_prov") is not None:
        require(keys["esim_prov"] == "1", "Unsupported provisioning flag")

    return keys


def decoded_keys(source):
    """Convert known missing decoded SIM fields to the handler's default comparison keys."""

    keys = normalize(source)

    for name, value in (("spn", ""), ("pnn", ""), ("gid1", "FF")):
        if name in keys and keys[name] is None:
            keys[name] = value

    return keys


def predicate(name, selector, keys):
    #
    # Unknown, known absent and present (including a literal empty string) differ.
    #

    if name not in keys:
        return None

    if keys[name] is None:
        return False

    if name == "imsi":
        bounds = re.fullmatch(r"range:([0-9]{15}),([0-9]{15})", fold(selector))
        require(bounds and bounds[1] <= bounds[2], "Invalid identifier range")

        return bounds[1] <= keys[name] <= bounds[2]

    return fold(keys[name]) == fold(selector)


class EventPlan:
    """Unverified selector parser, also used to build synthetic fixtures."""

    def __init__(self, source, decisions):
        self.event = source.name
        require(self.event in ("RunTime", "Uicc_RunOnce"), "Unknown event")
        require(
            len(source.rows) == len(source.lines) - 3
            and len(decisions) == len(source.paths),
            "Incomplete selector",
        )

        self.profiles = {}
        self.catalog = self.profiles
        self.order = []
        self.overlays = {}
        self.positions = defaultdict(list)
        self.retained = set()

        for i, (row, line) in enumerate(zip(source.rows, source.lines[2:-1])):
            payload, target, state, variant = row
            require(0 <= payload < len(decisions), "Missing payload")
            coord = (target, state, variant)

            raw = ET.fromstring(line)
            attributes = {fold(k): v for k, v in raw.items()}
            require(len(attributes) == len(raw.attrib), "Conflicting field names")

            metadata = {"data", "type", "settingsgroup", "profileid"}
            require(
                {"data", "type", "settingsgroup"} <= attributes.keys()
                and ("profileid" in attributes) == (raw.tag == "ProfileSet"),
                "Incomplete selector metadata",
            )

            fields = {k: v for k, v in attributes.items() if k not in metadata}

            if raw.tag == "ProfileSet":
                require(
                    {"mcc", "mnc", "uiname", "uiorder"} <= fields.keys()
                    and fields.keys() <= {
                        "mcc", "mnc", "uiname", "uiorder", "gid1",
                        "spn", "pnn", "esim_prov", "imsi",
                    }
                    and fields["uiname"]
                    and re.fullmatch(r"[0-9]+", fields["uiorder"])
                    and coord not in self.overlays,
                    "Unexpected profile selector",
                )

                group = self.profiles
                self.order.append(coord)
            else:
                require(
                    raw.tag == "ConfigurationSet"
                    and set(fields) in ({"mcc"}, {"iccid"})
                    and coord not in self.profiles,
                    "Unexpected configuration selector",
                )

                group = self.overlays

            require(group.setdefault(coord, fields) == fields, "Conflicting state")
            self.positions[coord].append(i)

            if decisions[payload][0] == SELECTED:
                require("iccid" not in fields, "Unresolved configuration selected")
                self.retained.add(i)

    def candidates(self, keys):
        """Complete unranked profile list plus this event's separate configurations."""

        return self._match(normalize(keys), self.catalog)

    def _match(self, keys, profiles):
        exact, partial, unknown, configurations, deferred = [], [], [], [], []

        for coord, fields in profiles.items():
            if any(fields[k] != keys[k] for k in ("mcc", "mnc")):
                continue

            tests = {
                k: predicate(k, v, keys)
                for k, v in fields.items()
                if k not in ("mcc", "mnc", "uiname", "uiorder")
            }

            if any(tests.get(k) is False for k in ("esim_prov", "imsi")):
                continue

            if None in tests.values():
                unknown.append(coord)
            elif False in tests.values():
                partial.append(coord)
            else:
                exact.append(coord)

        for coord, fields in self.overlays.items():
            if "iccid" in fields:
                deferred.append(coord)
            elif fields["mcc"] == keys["mcc"]:
                configurations.append(coord)

        return Candidates(*map(tuple, (exact, partial, unknown, configurations, deferred)))

    def picker(self, source, saved=None):
        """Local Profile_Selection query. Do not feed a picker name back as a synthetic key map."""

        keys = normalize(source)

        if saved is not None:
            saved = fold(saved)

        candidates = self._match(keys, self.catalog)

        if candidates.uncertain:
            return Picker((), "unknown")

        #
        # A partial match is eligible only in the absence of an exact match.
        # Beyond a bare operator pair, only the provisioning flag changes preference.
        # Numeric match count breaks duplicate names and orders the displayed list.
        #

        ranks = {}

        for coord in candidates.exact + candidates.fallback:
            fields = self.catalog[coord]
            count = sum(
                predicate(k, v, keys) for k, v in fields.items() if k not in ("uiname", "uiorder")
            )
            priority = (
                0 if coord in candidates.fallback else
                1 if count == 2 else
                3 if "esim_prov" in fields else
                2
            )
            ranks[coord] = (priority, count)

        #
        # Use source order when two profiles share a display name. Replace
        # the earlier entry only if the new one matches more fields.
        #

        active = {}

        for coord in self.order:
            if coord not in ranks:
                continue

            name = self.catalog[coord]["uiname"]
            priority, count = ranks[coord]

            if name in active:
                if ranks[active[name]][1] >= count:
                    continue
                del active[name]

            if active:
                old = ranks[next(iter(active.values()))][0]

                if priority < old:
                    continue

                if priority > old:
                    active.clear()

            active[name] = coord

        buckets = defaultdict(set)

        for coord in active.values():
            buckets[int(self.catalog[coord]["uiorder"]), ranks[coord][1]].add(coord)

        groups = tuple(frozenset(buckets[key]) for key in sorted(buckets))

        if not active:
            return Picker((), "empty")

        if saved is not None:
            names = [entry for name, entry in active.items() if fold(name) == saved]

            if len(names) == 1:
                return Picker(groups, "saved", names[0])

            if names:
                return Picker(groups, "choice")

        for group in groups:
            defaults = [
                entry for entry in group
                if ranks[entry][0] and self.catalog[entry]["uiorder"] == "0"
            ]

            if len(defaults) == 1:
                return Picker(groups, "default", defaults[0])

            if defaults:
                return Picker(groups, "choice")

        if len(active) == 1:
            return Picker(groups, "single", next(iter(active.values())))

        return Picker(groups, "choice")

    def ordinary(self, keys, one_time_done=None):
        """Ordinary event matching with a supplied name. No fallback or automatic choice."""

        if self.event == "Uicc_RunOnce":
            require(isinstance(one_time_done, bool), "One-time state required")

            if one_time_done:
                return Plan((), (), (), True)

        keys = normalize(keys)
        choices = self._match(keys, self.profiles)
        matched = list(choices.configurations)
        deferred = list(choices.deferred)

        for coord in choices.exact + choices.uncertain:
            fields = self.profiles[coord]
            results = [predicate(k, v, keys) for k, v in fields.items() if k != "uiorder"]

            if False in results:
                continue

            (deferred if None in results else matched).append(coord)

        rows = tuple(sorted(i for coord in matched for i in self.positions[coord]))
        pending = tuple(sorted(i for coord in deferred for i in self.positions[coord]))

        def targets(coords):
            return tuple(sorted({coord[0] for coord in coords if coord in self.profiles}))

        return Plan(
            rows,
            tuple(i for i in rows if i in self.retained),
            pending,
            False,
            targets(matched),
            targets(matched + deferred),
        )


@dataclass(frozen=True, eq=False, repr=False, slots=True)
class _VerifiedEventPlan(EventPlan):
    """Snapshot of the original row order, criteria and selection after Stage.verify()."""

    event: str
    profiles: Mapping
    catalog: Mapping
    order: tuple
    overlays: Mapping
    positions: Mapping
    retained: frozenset


def _read_only_fields(rows):
    return MappingProxyType({coord: MappingProxyType(fields) for coord, fields in rows.items()})


def plans(stage):
    """Return read-only plans for both events of a fresh cosaphone.recover result."""

    stage.verify()
    result = {}

    for source, decisions in zip(stage.events, stage.dispositions):
        result[source.name] = EventPlan(source, decisions)

    require(set(result) == {"RunTime", "Uicc_RunOnce"}, "Missing event")

    #
    # Every one-time profile in this package also occurs in the full runtime set.
    # Discovery always needs all 198 states, including the three held eSIM alternatives.
    #

    full = result["RunTime"].profiles
    once = result["Uicc_RunOnce"]

    require(
        all(full.get(coord) == fields for coord, fields in once.profiles.items()),
        "Incomplete runtime profile set",
    )

    #
    # Both events need the same ordered catalog, including repeated profile rows.
    # Never let a change through one event silently alter the other event's picker.
    #

    catalog = _read_only_fields(full)
    order = tuple(result["RunTime"].order)

    return MappingProxyType({
        name: _VerifiedEventPlan(
            name,
            catalog if name == "RunTime" else _read_only_fields(plan.profiles),
            catalog,
            order,
            _read_only_fields(plan.overlays),
            MappingProxyType({key: tuple(indices) for key, indices in plan.positions.items()}),
            frozenset(plan.retained),
        )
        for name, plan in result.items()
    })
