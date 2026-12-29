#++
#
# Module Name:
#
#     firstdetect.py
#
# Abstract:
#
#     Traces the order of assisted dialing settings at first SIM detection.
#     Models successful writes, interruptions and rollback in memory.
#
# Environment:
#
#     Offline analysis, Python 3
#
#--

"""Conditional first-detection traces for one machine-wide phone setting.

Only source ordinals and symbolic values survive selection. This models one
possible receiver after routing, conversion and policy have accepted a DWORD.
There is no registry, device, persistence or provisioning adapter.
"""

from dataclasses import dataclass
from enum import Enum, auto

from cosaphone import destination, require
from registryplan import Inventory


EVENT = "Uicc_RunOnce"
SETTING = "/calling/phonesettings/assisteddialsetting"
PATH = r"hkey_local_machine\software\microsoft\phone\settings\@assisteddialsetting"


@dataclass(frozen=True)
class Delivery:
    #
    # Keep selector row and actual payload separate from canonical value identity.
    #

    row: int
    payload: int
    parameters: int
    profile: bool
    token: tuple

    def __post_init__(self):
        require(
            all(type(n) is int and n >= 0 for n in (self.row, self.payload, self.parameters))
            and self.parameters > 0
            and type(self.profile) is bool,
            "Invalid source ordinals",
        )

        require(
            type(self.token) is tuple
            and len(self.token) == 3
            and type(self.token[0]) is tuple
            and len(self.token[0]) == 2
            and self.token[0][0] == EVENT
            and type(self.token[0][1]) is int
            and self.token[0][1] >= 0
            and self.token[1:] == (0, "boolean"),
            "Invalid canonical reference",
        )


def ordered(rows):
    """Only the implicit MCC-only and strict-superset profile pair is ordered here."""

    rows = tuple(rows)

    if not rows:
        return ()

    profiles = [row for row in rows if row.profile]
    configs = [row for row in rows if not row.profile]
    require(len(profiles) == 1 and len(configs) <= 1, "Unexpected first-detection sources")

    if configs:
        require(
            configs[0].parameters == 1
            and configs[0].row != profiles[0].row
            and configs[0].payload != profiles[0].payload,
            "Unexpected overlay",
        )

    return tuple(configs + profiles)


def scenarios(stage, mobile, *, already_done=False):
    """One trace per pinned profile state. No picker, saved identity or live SIM."""

    definition = mobile[SETTING]
    details = definition["Details"]

    require(
        destination(definition) == PATH
        and details["Atomic"] == 1
        and details["AtomicRoot"].casefold() == "/calling/phonesettings"
        and details["Type"] == 1
        and definition["Level"] == 1
        and definition["Apply"] == {"AtFirstSIMDetectOnly": 1, "ApplyPasses": 1920},
        "First-detection schema changed",
    )

    inventory = Inventory(stage, mobile)
    event = inventory.events[EVENT]

    sources = {
        i: fields
        for collection in (event.profiles, event.overlays)
        for coord, fields in collection.items()
        for i in event.positions[coord]
    }

    traces = []

    for fields in event.profiles.values():
        #
        # Match each original state with its own profile name and complete keys.
        #

        keys = dict.fromkeys(("gid1", "imsi", "pnn", "spn", "esim_prov"))
        keys.update({k: v for k, v in fields.items() if k != "uiorder"})

        if keys["imsi"]:
            keys["imsi"] = fields["imsi"].split(":")[1].split(",")[0]

        #
        # Inventory.match rejects unresolved retained rows or multiple targets.
        # Its merged payload list cannot establish the provenance of each row.
        #

        inventory.match(EVENT, keys, already_done)

        deliveries = []

        for i in event.ordinary(keys, already_done).retained:
            group = inventory.groups[inventory.edges[EVENT][i]]

            if not any(path == PATH for path, _ in group.entries):
                continue

            require(
                group.entries[0] == (PATH, "boolean")
                and group.scope == "machine"
                and not group.hold,
                "Unexpected first-detection receiver",
            )

            matched = sources[i]
            profile = "uiname" in matched

            require(
                {"mcc", "mnc", "uiname"} <= matched.keys()
                if profile
                else matched.keys() == {"mcc"},
                "Unverified priority relation",
            )

            deliveries.append(
                Delivery(i, group.source[1], len(group.entries), profile, group.canonical[0])
            )

        traces.append(ordered(deliveries))

    return tuple(traces)


class Prior(Enum):
    MISSING = auto()
    DWORD_ZERO = auto()
    DWORD_ONE = auto()
    OTHER_TYPE = auto()


class Failure(Enum):
    NONE = auto()
    BEFORE_WRITE = auto()
    AFTER_WRITE = auto()


class Result(Enum):
    ACCEPTED = auto()
    TYPE_MISMATCH = auto()
    BEFORE_WRITE = auto()
    AFTER_WRITE = auto()


@dataclass(frozen=True)
class Attempt:
    delivery: Delivery
    previous: Prior | tuple
    result: Result


class Receiver:
    """One symbolic DWORD shared across detection events and synthetic SIMs.

    The original raw booleans are intentionally opaque. Prior DWORDs describe
    independent fixtures and cannot be compared to private operator values.
    """

    def __init__(self, prior=Prior.MISSING):
        require(isinstance(prior, Prior), "Unknown prior state")

        self._value = prior
        self._history = []

    @property
    def value(self):
        return self._value

    def visit(self, delivery, failure=Failure.NONE):
        require(
            isinstance(delivery, Delivery)
            and isinstance(failure, Failure),
            "Invalid visit",
        )

        before = self._value

        if before is Prior.OTHER_TYPE:
            return Attempt(delivery, before, Result.TYPE_MISMATCH)

        if failure is Failure.BEFORE_WRITE:
            return Attempt(delivery, before, Result.BEFORE_WRITE)

        #
        # A failure after the write still changes the simulated state. Keep
        # the attempt in the history so the caller can explicitly undo it.
        #

        result = Result.AFTER_WRITE if failure is Failure.AFTER_WRITE else Result.ACCEPTED
        attempt = Attempt(delivery, before, result)

        self._history.append(attempt)
        self._value = delivery.token

        return attempt

    def undo(self, attempt):
        """Explicit hypothetical single-write rollback. Never infer engine rollback."""

        require(self._history and self._history[-1] is attempt, "Stale or unwritten attempt")

        self._history.pop()
        self._value = attempt.previous
