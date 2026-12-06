"""Python value objects backed by iiResource's native contract checks."""
from __future__ import annotations

import ctypes
import ctypes.util
import os
import sys
from dataclasses import dataclass, field
from enum import IntEnum
from pathlib import Path


class ResourceError(ValueError):
    """The resource data violates the native structural contract."""


_native = None


class Evidence(IntEnum):
    UNKNOWN = 0
    OBSERVED = 1
    VERIFIED = 2
    FAILED = 3


class Availability(IntEnum):
    UNKNOWN = 0
    AVAILABLE = 1
    DISCONNECTED = 2
    PERMISSION_DENIED = 3
    ERROR = 4


class ReplicaState(IntEnum):
    UNKNOWN = 0
    REPORTED_PRESENT = 1
    VERIFIED_PRESENT = 2
    UNAVAILABLE = 3


def _configure_library(candidate, *, operations):
    """Configure an already selected native library name or path."""
    library = ctypes.CDLL(candidate)
    text = ctypes.c_char_p
    for function, count in (("iiresource_validate_resource", 4), ("iiresource_validate_revision", 5),
                            ("iiresource_validate_location", 4), ("iiresource_validate_replica", 5)):
        method = getattr(library, function)
        method.argtypes = [text] * count + ([] if function == "iiresource_validate_resource" else [ctypes.c_int])
        method.restype = ctypes.c_int
    text_array = ctypes.POINTER(text)
    library.iiresource_validate_links.argtypes = [text, text, text, text, text_array, ctypes.c_size_t,
                                                 text_array, text_array, text_array, ctypes.c_size_t]
    library.iiresource_validate_links.restype = ctypes.c_int
    library.iiresource_error_message.argtypes = [ctypes.c_int]
    library.iiresource_error_message.restype = text
    if operations:
        library.iiresource_locate_external.argtypes = [ctypes.POINTER(_CLocatorRequest), ctypes.POINTER(_CLocatorResult),
                                                       ctypes.POINTER(ctypes.c_size_t), ctypes.c_size_t]
        library.iiresource_locate_external.restype = ctypes.c_int
        library.iiresource_validate_invalidation.argtypes = [ctypes.POINTER(_CInvalidationEvent)]
        library.iiresource_validate_invalidation.restype = ctypes.c_int
        library.iiresource_resolve_linked_revision.argtypes = [ctypes.POINTER(_CRevisionRequest), ctypes.POINTER(_CRevisionResult)]
        library.iiresource_resolve_linked_revision.restype = ctypes.c_int
        library.iiresource_coordinate_purge.argtypes = [ctypes.POINTER(_CPurgeRequest), ctypes.POINTER(_CPurgeDecision),
                                                       ctypes.c_size_t, ctypes.POINTER(_CPurgeSummary)]
        library.iiresource_coordinate_purge.restype = ctypes.c_int
        selected_purge = getattr(library, "iiresource_coordinate_selected_purge", None)
        if selected_purge is not None:
            selected_purge.argtypes = [ctypes.POINTER(_CPurgeRequest), ctypes.POINTER(_CPurgeDecision),
                                       ctypes.c_size_t, ctypes.POINTER(_CPurgeSummary)]
            selected_purge.restype = ctypes.c_int
    return library


def load_library(path):
    """Load a caller-selected absolute iiResource C library path, without searching."""
    candidate = os.fspath(path)
    if not os.path.isabs(candidate):
        raise ValueError("an absolute native library path is required")
    return _configure_library(candidate, operations=True)


def _library():
    # Preserve the older value API's discovery behavior for existing consumers.
    global _native
    if _native is not None:
        return _native
    name = "iiResourceC.dll" if sys.platform == "win32" else "libiiResourceC.dylib" if sys.platform == "darwin" else "libiiResourceC.so"
    candidate = os.environ.get("IIRESOURCE_LIBRARY")
    if not candidate:
        libdir = Path(__file__).resolve().parent.parent
        locations = (libdir / name, libdir.parent / "bin" / name)
        candidate = next((str(local) for local in locations if local.is_file()), None) or ctypes.util.find_library("iiResourceC") or name
    _native = _configure_library(candidate, operations=False)
    return _native


def _encode(value: str | None):
    if value is None:
        return None
    if not isinstance(value, str):
        raise TypeError("resource values must be strings")
    if "\0" in value:
        raise ValueError("resource values cannot contain NUL")
    return value.encode("utf-8")


def _check(code: int, library=None):
    if code:
        raise ResourceError((library if library is not None else _library()).iiresource_error_message(code).decode("utf-8"))


def _array(values):
    return (ctypes.c_char_p * len(values))(*(_encode(value) for value in values))


@dataclass(frozen=True)
class Resource:
    id: str
    display_name: str = ""
    display_path: str = ""
    observed_revision: str | None = None

    def validate(self):
        _check(_library().iiresource_validate_resource(*map(_encode, (self.id, self.display_name, self.display_path, self.observed_revision))))


@dataclass(frozen=True)
class ContentRevision:
    id: str
    resource_id: str
    base_revision: str | None = None
    digest_algorithm: str | None = None
    digest_value: str | None = None
    digest_evidence: Evidence = Evidence.UNKNOWN

    def validate(self):
        _check(_library().iiresource_validate_revision(*map(_encode, (self.id, self.resource_id, self.base_revision, self.digest_algorithm, self.digest_value)), int(self.digest_evidence)))


@dataclass(frozen=True)
class Location:
    id: str | None = None
    storage_id: str = ""
    node_id: str | None = None
    locator: str = ""
    availability: Availability = Availability.UNKNOWN

    def validate(self):
        _check(_library().iiresource_validate_location(*map(_encode, (self.id, self.storage_id, self.node_id, self.locator)), int(self.availability)))


@dataclass(frozen=True)
class Replica:
    id: str
    resource_id: str
    revision_id: str
    location_id: str | None = None
    locator_hint: str = ""
    state: ReplicaState = ReplicaState.UNKNOWN

    def validate(self):
        _check(_library().iiresource_validate_replica(*map(_encode, (self.id, self.resource_id, self.revision_id, self.location_id, self.locator_hint)), int(self.state)))


@dataclass(frozen=True)
class Snapshot:
    resource: Resource
    revision: ContentRevision | None = None
    locations: list[Location] = field(default_factory=list)
    replicas: list[Replica] = field(default_factory=list)

    def validate(self):
        self.resource.validate()
        if self.revision is not None:
            self.revision.validate()
        for value in (*self.locations, *self.replicas):
            value.validate()
        locations = _array([value.id for value in self.locations if value.id is not None])
        replica_ids = _array([value.id for value in self.replicas])
        replica_resources = _array([value.resource_id for value in self.replicas])
        replica_revisions = _array([value.revision_id for value in self.replicas])
        _check(_library().iiresource_validate_links(_encode(self.resource.id), _encode(self.resource.observed_revision),
            _encode(self.revision.id if self.revision else None), _encode(self.revision.resource_id if self.revision else None),
            locations, len(locations), replica_ids, replica_resources, replica_revisions, len(replica_ids)))


class LocateStatus(IntEnum):
    UNKNOWN = 0
    VERIFIED = 1
    OBSERVED = 2
    AMBIGUOUS = 3
    UNAVAILABLE = 4
    NOT_FOUND = 5


class ExternalPresence(IntEnum):
    UNKNOWN = 0
    PRESENT = 1
    MISSING = 2


class RevisionRelation(IntEnum):
    UNKNOWN = 0
    UNCHANGED = 1
    CHANGED = 2
    MISSING = 3
    UNAVAILABLE = 4
    DIFFERENT_RESOURCE = 5
    CONTENT_CHANGED = 6
    METADATA_CHANGED = 7
    DIGEST_MATCHES = 8
    METADATA_MATCHES = 9
    EVIDENCE_CONFLICT = 10


class EvidenceComparison(IntEnum):
    UNKNOWN = 0
    MATCHES = 1
    DIFFERENT = 2
    INCOMPARABLE = 3


class InvalidationReason(IntEnum):
    REVISION_CHANGED = 0
    RESOURCE_MISSING = 1
    IDENTITY_CHANGED = 2
    CONTENT_CHANGED = 3
    METADATA_CHANGED = 4
    EVIDENCE_CONFLICT = 5


class PurgeEligibility(IntEnum):
    UNKNOWN = 0
    PERMITTED = 1
    IN_USE = 2
    PROTECTED = 3


class PurgeReceiptStatus(IntEnum):
    PURGED = 0
    ALREADY_ABSENT = 1
    FAILED = 2


class PurgeOutcome(IntEnum):
    NOT_SELECTED = 0
    PENDING = 1
    BLOCKED = 2
    UNKNOWN = 3
    PURGED = 4
    ALREADY_ABSENT = 5
    FAILED = 6
    UNVERIFIED = 7


class PurgeCompletion(IntEnum):
    IN_PROGRESS = 0
    COMPLETE = 1
    FAILED = 2


# These ctypes layouts mirror the public C ABI; input string storage is retained
# by ctypes until the call returns. Returned borrowed strings are copied at once.
class _CExternalObservation(ctypes.Structure):
    _fields_ = [(key, ctypes.c_char_p) for key in ("observation_id", "resource_id", "location_id", "storage_id", "node_id", "locator")] + [
        ("availability", ctypes.c_int), ("identity_evidence", ctypes.c_int)]


class _CLocatorRequest(ctypes.Structure):
    _fields_ = [("resource_id", ctypes.c_char_p), ("search_complete", ctypes.c_int),
                ("observations", ctypes.POINTER(_CExternalObservation)), ("observation_count", ctypes.c_size_t)]


class _CLocatorResult(ctypes.Structure):
    _fields_ = [("status", ctypes.c_int), ("has_selection", ctypes.c_int),
                ("selected_index", ctypes.c_size_t), ("candidate_count", ctypes.c_size_t)]


class _CInvalidationEvent(ctypes.Structure):
    _fields_ = [("resource_id", ctypes.c_char_p), ("source_lifetime", ctypes.c_char_p),
                ("sequence", ctypes.c_uint64), ("reason", ctypes.c_int),
                ("previous_revision", ctypes.c_char_p), ("observed_revision", ctypes.c_char_p),
                ("observed_resource_id", ctypes.c_char_p), ("evidence", ctypes.c_int)]


class _CVersionEvidence(ctypes.Structure):
    _fields_ = [("digest_algorithm", ctypes.c_char_p), ("digest_value", ctypes.c_char_p), ("digest_evidence", ctypes.c_int),
                ("has_size", ctypes.c_int), ("size_bytes", ctypes.c_uint64), ("size_evidence", ctypes.c_int),
                ("has_modified_time", ctypes.c_int), ("modified_time_ns", ctypes.c_int64), ("time_basis", ctypes.c_char_p),
                ("modified_time_evidence", ctypes.c_int)]


class _CRevisionRequest(ctypes.Structure):
    _fields_ = [(key, ctypes.c_char_p) for key in ("resource_id", "linked_revision", "observed_resource", "observed_revision")] + [
        (key, ctypes.c_int) for key in ("presence", "availability", "presence_evidence", "identity_evidence", "revision_evidence")] + [
        ("source_lifetime", ctypes.c_char_p), ("sequence", ctypes.c_uint64),
        ("linked_evidence", _CVersionEvidence), ("observed_evidence", _CVersionEvidence)]


class _CRevisionResult(ctypes.Structure):
    _fields_ = [("relation", ctypes.c_int), ("evidence", ctypes.c_int), ("has_event", ctypes.c_int), ("event", _CInvalidationEvent),
                ("digest_comparison", ctypes.c_int), ("size_comparison", ctypes.c_int), ("modified_time_comparison", ctypes.c_int)]


class _CPurgeTarget(ctypes.Structure):
    _fields_ = [(key, ctypes.c_char_p) for key in ("target_id", "owner_id", "generation", "category", "resource_id")] + [
        ("eligibility", ctypes.c_int), ("has_estimated_bytes", ctypes.c_int), ("estimated_bytes", ctypes.c_uint64)]


class _CPurgeReceipt(ctypes.Structure):
    _fields_ = [(key, ctypes.c_char_p) for key in ("request_id", "target_id", "owner_id", "generation")] + [
        ("status", ctypes.c_int), ("has_reclaimed_bytes", ctypes.c_int), ("reclaimed_bytes", ctypes.c_uint64), ("detail", ctypes.c_char_p),
        ("application_id", ctypes.c_char_p), ("registry_lifetime", ctypes.c_char_p), ("registry_revision", ctypes.c_uint64),
        ("quiesced", ctypes.c_int), ("has_remaining_units", ctypes.c_int), ("remaining_units", ctypes.c_uint64),
        ("release_evidence", ctypes.c_int)]


class _CPurgeRequest(ctypes.Structure):
    _fields_ = [("request_id", ctypes.c_char_p), ("targets", ctypes.POINTER(_CPurgeTarget)), ("target_count", ctypes.c_size_t),
                ("selected_target_ids", ctypes.POINTER(ctypes.c_char_p)), ("selected_count", ctypes.c_size_t),
                ("receipts", ctypes.POINTER(_CPurgeReceipt)), ("receipt_count", ctypes.c_size_t),
                ("application_id", ctypes.c_char_p), ("registry_lifetime", ctypes.c_char_p), ("registry_revision", ctypes.c_uint64),
                ("registry_sealed", ctypes.c_int), ("registry_complete", ctypes.c_int)]


class _CPurgeDecision(ctypes.Structure):
    _fields_ = [("outcome", ctypes.c_int), ("has_reclaimed_bytes", ctypes.c_int),
                ("reclaimed_bytes", ctypes.c_uint64), ("detail", ctypes.c_char_p),
                ("force_stop_and_release", ctypes.c_int), ("requires_quiescence", ctypes.c_int), ("has_remaining_units", ctypes.c_int),
                ("remaining_units", ctypes.c_uint64), ("release_evidence", ctypes.c_int)]


class _CPurgeSummary(ctypes.Structure):
    _fields_ = [("reported_bytes", ctypes.c_uint64), ("unmeasured_purges", ctypes.c_size_t),
                ("completion", ctypes.c_int), ("all_returned", ctypes.c_int)]


def _enum(enum_type, value):
    """Reject out-of-range enum values before ctypes can truncate them."""
    if not isinstance(value, int) or isinstance(value, bool):
        raise TypeError("enum values must be integers")
    return int(enum_type(value))


def _uint64(value):
    """Validate counts and sequences before passing them to an unsigned C ABI."""
    if not isinstance(value, int) or isinstance(value, bool) or not 0 <= value <= 0xFFFFFFFFFFFFFFFF:
        raise ValueError("value must be an unsigned 64-bit integer")
    return value


def _int64(value):
    """Reject timestamps that cannot be represented as signed Unix nanoseconds."""
    if not isinstance(value, int) or isinstance(value, bool) or not -(1 << 63) <= value < (1 << 63):
        raise ValueError("value must be a signed 64-bit integer")
    return value


def _bool(value, name):
    if not isinstance(value, bool):
        raise TypeError(f"{name} must be bool")
    return int(value)


def _decoded(value):
    return None if value is None else value.decode("utf-8")


@dataclass(frozen=True)
class ExternalResourceObservation:
    """One host-provided identity and location observation, with explicit evidence."""
    observation_id: str
    resource_id: str
    location: Location
    identity_evidence: Evidence = Evidence.UNKNOWN


@dataclass(frozen=True)
class ExternalResourceLocatorRequest:
    """Observation snapshot and whether the host completed its selected scope."""
    resource_id: str
    search_complete: bool = False
    observations: list[ExternalResourceObservation] = field(default_factory=list)


@dataclass(frozen=True)
class ExternalResourceLocatorResult:
    """Candidate indexes reference the request; one candidate may be selected."""
    status: LocateStatus
    candidate_indices: list[int]
    selected_index: int | None


class ExternalResourceLocator:
    """Locate from supplied observations without filesystem or network access."""

    def __init__(self, library):
        """Retain the caller-supplied native binding for this proxy's lifetime."""
        if library is None:
            raise TypeError("an explicit native library is required")
        self._library = library

    def execute(self, request: ExternalResourceLocatorRequest) -> ExternalResourceLocatorResult:
        if not isinstance(request.search_complete, bool):
            raise TypeError("search_complete must be bool")
        observations = []
        for item in request.observations:
            location = item.location
            observations.append(_CExternalObservation(*map(_encode, (item.observation_id, item.resource_id, location.id,
                location.storage_id, location.node_id, location.locator)), _enum(Availability, location.availability),
                _enum(Evidence, item.identity_evidence)))
        array = (_CExternalObservation * len(observations))(*observations)
        inputs = _CLocatorRequest(_encode(request.resource_id), int(request.search_complete), array, len(array))
        outputs = _CLocatorResult()
        indices = (ctypes.c_size_t * len(array))()
        _check(self._library.iiresource_locate_external(ctypes.byref(inputs), ctypes.byref(outputs), indices, len(indices)), self._library)
        return ExternalResourceLocatorResult(LocateStatus(outputs.status), list(indices[:outputs.candidate_count]),
                                             outputs.selected_index if outputs.has_selection else None)


@dataclass(frozen=True)
class ResourceInvalidationEvent:
    """A lifetime-scoped event value; the host delivers it and detects sequence gaps."""
    resource_id: str
    source_lifetime: str
    sequence: int
    reason: InvalidationReason
    previous_revision: str | None = None
    observed_revision: str | None = None
    observed_resource_id: str | None = None
    evidence: Evidence = Evidence.UNKNOWN

    def validate(self, library):
        """Check structural consistency, without proving origin or delivery order."""
        if library is None:
            raise TypeError("an explicit native library is required")
        event = _CInvalidationEvent(_encode(self.resource_id), _encode(self.source_lifetime), _uint64(self.sequence),
            _enum(InvalidationReason, self.reason), _encode(self.previous_revision), _encode(self.observed_revision),
            _encode(self.observed_resource_id), _enum(Evidence, self.evidence))
        _check(library.iiresource_validate_invalidation(ctypes.byref(event)), library)


def _event(value):
    return ResourceInvalidationEvent(_decoded(value.resource_id), _decoded(value.source_lifetime), value.sequence,
        InvalidationReason(value.reason), _decoded(value.previous_revision), _decoded(value.observed_revision),
        _decoded(value.observed_resource_id), Evidence(value.evidence))


@dataclass(frozen=True)
class Digest:
    """A caller-provided digest and evidence; never a resource or revision ID."""
    algorithm: str
    value: str
    evidence: Evidence = Evidence.UNKNOWN


@dataclass(frozen=True)
class ObservedSize:
    """A byte count and the host's stated evidence level."""
    bytes: int
    evidence: Evidence = Evidence.UNKNOWN


@dataclass(frozen=True)
class ObservedModifiedTime:
    """A signed Unix-nanosecond value with an explicit clock/precision basis."""
    unix_nanoseconds: int
    basis: str
    evidence: Evidence = Evidence.UNKNOWN


@dataclass(frozen=True)
class ResourceVersionEvidence:
    """Optional content and metadata observations for one resource snapshot."""
    digest: Digest | None = None
    size: ObservedSize | None = None
    modified_time: ObservedModifiedTime | None = None


def _version(value):
    digest, size, modified = value.digest, value.size, value.modified_time
    return _CVersionEvidence(_encode(digest.algorithm) if digest else None, _encode(digest.value) if digest else None,
        _enum(Evidence, digest.evidence) if digest else int(Evidence.UNKNOWN), int(size is not None),
        _uint64(size.bytes) if size else 0, _enum(Evidence, size.evidence) if size else int(Evidence.UNKNOWN),
        int(modified is not None), _int64(modified.unix_nanoseconds) if modified else 0,
        _encode(modified.basis) if modified else None, _enum(Evidence, modified.evidence) if modified else int(Evidence.UNKNOWN))


@dataclass(frozen=True)
class LinkedResourceRevisionRequest:
    """A single explicit linked-resource observation and its evidence."""
    resource_id: str
    linked_revision: str | None = None
    observed_resource: str | None = None
    observed_revision: str | None = None
    presence: ExternalPresence = ExternalPresence.UNKNOWN
    availability: Availability = Availability.UNKNOWN
    presence_evidence: Evidence = Evidence.UNKNOWN
    identity_evidence: Evidence = Evidence.UNKNOWN
    revision_evidence: Evidence = Evidence.UNKNOWN
    source_lifetime: str = ""
    sequence: int = 0
    linked_evidence: ResourceVersionEvidence = field(default_factory=ResourceVersionEvidence)
    observed_evidence: ResourceVersionEvidence = field(default_factory=ResourceVersionEvidence)


@dataclass(frozen=True)
class LinkedResourceRevisionResult:
    """An evidence-qualified relation and optional lifetime-scoped event."""
    relation: RevisionRelation
    evidence: Evidence
    event: ResourceInvalidationEvent | None
    digest_comparison: EvidenceComparison = EvidenceComparison.UNKNOWN
    size_comparison: EvidenceComparison = EvidenceComparison.UNKNOWN
    modified_time_comparison: EvidenceComparison = EvidenceComparison.UNKNOWN


class LinkedResourceRevisionResolver:
    """Compare observations without reading or rebinding the underlying resource."""

    def __init__(self, library):
        """Retain the caller-supplied native binding for this proxy's lifetime."""
        if library is None:
            raise TypeError("an explicit native library is required")
        self._library = library

    def execute(self, request: LinkedResourceRevisionRequest) -> LinkedResourceRevisionResult:
        linked = _version(request.linked_evidence)
        observed = _version(request.observed_evidence)
        inputs = _CRevisionRequest(*map(_encode, (request.resource_id, request.linked_revision, request.observed_resource,
            request.observed_revision)), _enum(ExternalPresence, request.presence), _enum(Availability, request.availability),
            _enum(Evidence, request.presence_evidence), _enum(Evidence, request.identity_evidence),
            _enum(Evidence, request.revision_evidence), _encode(request.source_lifetime), _uint64(request.sequence), linked, observed)
        outputs = _CRevisionResult()
        _check(self._library.iiresource_resolve_linked_revision(ctypes.byref(inputs), ctypes.byref(outputs)), self._library)
        return LinkedResourceRevisionResult(RevisionRelation(outputs.relation), Evidence(outputs.evidence),
            _event(outputs.event) if outputs.has_event else None, EvidenceComparison(outputs.digest_comparison),
            EvidenceComparison(outputs.size_comparison), EvidenceComparison(outputs.modified_time_comparison))


@dataclass(frozen=True)
class CachePurgeTarget:
    """Owner-registered temporary target with an opaque generation and category."""
    target_id: str
    owner_id: str
    generation: str
    category: str
    resource_id: str | None = None
    eligibility: PurgeEligibility = PurgeEligibility.UNKNOWN
    estimated_bytes: int | None = None


@dataclass(frozen=True)
class CachePurgeReceipt:
    """Owner attestation: quiescence, remaining units and verified release.

    The host keeps registration sealed and binds this report to the exact
    application, registry lifetime and revision until reconciliation.
    """
    request_id: str
    target_id: str
    owner_id: str
    generation: str
    status: PurgeReceiptStatus
    reclaimed_bytes: int | None = None
    detail: str = ""
    application_id: str = ""
    registry_lifetime: str = ""
    registry_revision: int = 0
    quiesced: bool = False
    remaining_units: int | None = None
    release_evidence: Evidence = Evidence.UNKNOWN


@dataclass(frozen=True)
class ResourceRegistrySnapshot:
    """App-attested inventory; the host keeps registration sealed during cleanup."""
    application_id: str
    lifetime: str
    revision: int
    sealed: bool
    complete: bool
    targets: list[CachePurgeTarget] = field(default_factory=list)


@dataclass(frozen=True)
class CachePurgeRequest:
    """All registered targets, sealed registry metadata and optional owner receipts."""
    request_id: str
    targets: list[CachePurgeTarget] = field(default_factory=list)
    selected_target_ids: list[str] = field(default_factory=list)
    receipts: list[CachePurgeReceipt] = field(default_factory=list)
    registry: ResourceRegistrySnapshot | None = None


@dataclass(frozen=True)
class CachePurgeDecision:
    """Outstanding force directive and pending, verified or failed outcome.

    A verified completed target has no outstanding force directive.
    """
    target_id: str
    outcome: PurgeOutcome
    reclaimed_bytes: int | None
    detail: str
    force_stop_and_release: bool
    requires_quiescence: bool
    remaining_units: int | None
    release_evidence: Evidence


@dataclass(frozen=True)
class CachePurgeResult:
    """Independent outcomes and byte counts reported by owners."""
    decisions: list[CachePurgeDecision]
    reported_bytes: int
    unmeasured_purges: int
    completion: PurgeCompletion
    all_returned: bool


def _coordinate_purge(library, request: CachePurgeRequest, *, selected_only: bool) -> CachePurgeResult:
    """Marshal immutable caller data and copy native outputs before returning.

    No resource is released here. The supplied library and all request values
    must remain valid for this call; owner effects and serialization are external.
    """
    if request.registry is None:
        raise ValueError("a sealed, complete resource registry snapshot is required")
    registry = request.registry
    target_values = list(registry.targets)
    known = {item.target_id: item for item in target_values}
    if any(known.get(item.target_id) != item for item in request.targets):
        raise ValueError("legacy targets must agree with the registry inventory")
    targets = []
    for item in target_values:
        targets.append(_CPurgeTarget(*map(_encode, (item.target_id, item.owner_id, item.generation, item.category, item.resource_id)),
            _enum(PurgeEligibility, item.eligibility), int(item.estimated_bytes is not None),
            0 if item.estimated_bytes is None else _uint64(item.estimated_bytes)))
    receipts = []
    for item in request.receipts:
        receipts.append(_CPurgeReceipt(*map(_encode, (item.request_id, item.target_id, item.owner_id, item.generation)),
            _enum(PurgeReceiptStatus, item.status), int(item.reclaimed_bytes is not None),
            0 if item.reclaimed_bytes is None else _uint64(item.reclaimed_bytes), _encode(item.detail),
            _encode(item.application_id), _encode(item.registry_lifetime), _uint64(item.registry_revision),
            _bool(item.quiesced, "quiesced"), int(item.remaining_units is not None),
            0 if item.remaining_units is None else _uint64(item.remaining_units), _enum(Evidence, item.release_evidence)))
    c_targets = (_CPurgeTarget * len(targets))(*targets)
    c_receipts = (_CPurgeReceipt * len(receipts))(*receipts)
    selected = _array(request.selected_target_ids)
    inputs = _CPurgeRequest(_encode(request.request_id), c_targets, len(c_targets), selected, len(selected), c_receipts, len(c_receipts),
        _encode(registry.application_id), _encode(registry.lifetime), _uint64(registry.revision),
        _bool(registry.sealed, "registry.sealed"), _bool(registry.complete, "registry.complete"))
    decisions = (_CPurgeDecision * len(c_targets))()
    summary = _CPurgeSummary()
    function = getattr(library, "iiresource_coordinate_selected_purge" if selected_only else "iiresource_coordinate_purge", None)
    if function is None:
        raise ResourceError("selected purge requires a newer explicit iiResource library")
    _check(function(ctypes.byref(inputs), decisions, len(decisions), ctypes.byref(summary)), library)
    output = [CachePurgeDecision(target_values[i].target_id, PurgeOutcome(item.outcome),
                item.reclaimed_bytes if item.has_reclaimed_bytes else None, _decoded(item.detail) or "",
                bool(item.force_stop_and_release), bool(item.requires_quiescence),
                item.remaining_units if item.has_remaining_units else None, Evidence(item.release_evidence))
              for i, item in enumerate(decisions)]
    return CachePurgeResult(output, summary.reported_bytes, summary.unmeasured_purges,
                            PurgeCompletion(summary.completion), bool(summary.all_returned))


class CachePurgeCoordinator:
    """Plan all registered targets; the host performs all real effects."""

    def __init__(self, library):
        """Retain the explicitly supplied native binding for this proxy's lifetime."""
        if library is None:
            raise TypeError("an explicit native library is required")
        self._library = library

    def execute(self, request: CachePurgeRequest) -> CachePurgeResult:
        """Return full-scope directives or reconcile explicit owner reports."""
        return _coordinate_purge(self._library, request, selected_only=False)


class SelectedPurgeCoordinator:
    """Plan only explicit registered targets, with no access to those resources."""

    def __init__(self, library):
        """Retain the caller-provided native binding; never locate one implicitly."""
        if library is None:
            raise TypeError("an explicit native library is required")
        self._library = library

    def execute(self, request: CachePurgeRequest) -> CachePurgeResult:
        """Validate selected owners and receipts; the caller runs all effects.

        Invalid selection or stale evidence raises ResourceError. Independent
        immutable requests may be evaluated concurrently with an appropriate
        native library; the host serializes resource effects and their lifetime.
        """
        return _coordinate_purge(self._library, request, selected_only=True)
