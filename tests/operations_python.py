import os
import iiresource as module

from iiresource import (
    Availability, CachePurgeCoordinator, CachePurgeReceipt, CachePurgeRequest,
    CachePurgeTarget, Evidence, ExternalPresence, ExternalResourceLocator,
    ExternalResourceLocatorRequest, ExternalResourceObservation, InvalidationReason, EvidenceComparison,
    LinkedResourceRevisionRequest, LinkedResourceRevisionResolver, LocateStatus,
    Location, PurgeEligibility, PurgeOutcome, PurgeReceiptStatus, PurgeCompletion, ResourceRegistrySnapshot, ResourceError, Digest,
    ObservedSize, ObservedModifiedTime, ResourceVersionEvidence,
    RevisionRelation, load_library,
)

library = load_library(os.environ["IIRESOURCE_LIBRARY"])
assert module._native is None
try:
    load_library("iiResourceC")
except ValueError:
    pass
else:
    raise AssertionError("implicit native library search accepted")
try:
    ExternalResourceLocator()
except TypeError:
    pass
else:
    raise AssertionError("native dependency was not explicit")

observation = ExternalResourceObservation("observation", "asset", Location(storage_id="disk", locator="/a", availability=Availability.AVAILABLE), Evidence.VERIFIED)
located = ExternalResourceLocator(library).execute(ExternalResourceLocatorRequest("asset", False, [observation]))
assert located.status == LocateStatus.VERIFIED and located.selected_index == 0 and located.candidate_indices == [0]
unknown = ExternalResourceLocator(library).execute(ExternalResourceLocatorRequest("asset", False, []))
assert unknown.status == LocateStatus.UNKNOWN

request = LinkedResourceRevisionRequest("asset", "old", "asset", "new", ExternalPresence.PRESENT,
    Availability.AVAILABLE, Evidence.OBSERVED, Evidence.VERIFIED, Evidence.VERIFIED, "lifetime", 1)
revision = LinkedResourceRevisionResolver(library).execute(request)
assert revision.relation == RevisionRelation.CHANGED and revision.event.reason == InvalidationReason.REVISION_CHANGED
assert revision.event.evidence == Evidence.OBSERVED
revision.event.validate(library)
without_ids = LinkedResourceRevisionRequest("asset", observed_resource="asset", presence=ExternalPresence.PRESENT,
    availability=Availability.AVAILABLE, presence_evidence=Evidence.OBSERVED, identity_evidence=Evidence.VERIFIED,
    source_lifetime="lifetime", sequence=2,
    linked_evidence=ResourceVersionEvidence(Digest("sha256", "before", Evidence.VERIFIED), ObservedSize(12, Evidence.OBSERVED),
        ObservedModifiedTime(10, "unix-ns:1ns", Evidence.OBSERVED)),
    observed_evidence=ResourceVersionEvidence(Digest("sha256", "after", Evidence.VERIFIED), ObservedSize(12, Evidence.OBSERVED),
        ObservedModifiedTime(11, "unix-ns:1ns", Evidence.OBSERVED)))
compared = LinkedResourceRevisionResolver(library).execute(without_ids)
assert compared.relation == RevisionRelation.CONTENT_CHANGED and compared.digest_comparison == EvidenceComparison.DIFFERENT
assert compared.event.observed_revision is None and compared.modified_time_comparison == EvidenceComparison.DIFFERENT
try:
    bad_time = ResourceVersionEvidence(modified_time=ObservedModifiedTime(1 << 63, "unix-ns", Evidence.OBSERVED))
    LinkedResourceRevisionResolver(library).execute(LinkedResourceRevisionRequest("asset", source_lifetime="scope", sequence=1, linked_evidence=bad_time))
except ValueError:
    pass
else:
    raise AssertionError("out-of-range timestamp was silently wrapped")

targets = [CachePurgeTarget("undo", "editor", "g1", "history", eligibility=PurgeEligibility.PERMITTED, estimated_bytes=100),
           CachePurgeTarget("clipboard", "shell", "g2", "clipboard", eligibility=PurgeEligibility.PROTECTED),
           CachePurgeTarget("busy", "renderer", "g3", "gpu-compute", eligibility=PurgeEligibility.IN_USE),
           CachePurgeTarget("memory", "allocator", "g4", "cpu-memory", eligibility=PurgeEligibility.UNKNOWN)]
registry = ResourceRegistrySnapshot("app", "life", 3, True, True, targets)
selection = ["undo"]
plan = CachePurgeCoordinator(library).execute(CachePurgeRequest("request", targets, selection, registry=registry))
assert all(d.outcome == PurgeOutcome.PENDING and d.force_stop_and_release and d.requires_quiescence for d in plan.decisions)
assert not plan.all_returned and plan.completion == PurgeCompletion.IN_PROGRESS
snapshot_only = CachePurgeCoordinator(library).execute(CachePurgeRequest("request", registry=registry))
assert len(snapshot_only.decisions) == len(targets) and snapshot_only.decisions[-1].target_id == "memory"
partial_hint = CachePurgeCoordinator(library).execute(CachePurgeRequest("request", targets[:1], ["missing", "missing"], registry=registry))
assert len(partial_hint.decisions) == len(targets)
try:
    wrong = CachePurgeTarget("undo", "editor", "stale", "history", eligibility=PurgeEligibility.PERMITTED, estimated_bytes=100)
    CachePurgeCoordinator(library).execute(CachePurgeRequest("request", [wrong], selection, registry=registry))
except ValueError:
    pass
else:
    raise AssertionError("conflicting legacy target generation was accepted")
receipt = CachePurgeReceipt("request", "undo", "editor", "g1", PurgeReceiptStatus.PURGED, 40,
    application_id="app", registry_lifetime="life", registry_revision=3, quiesced=True, remaining_units=0, release_evidence=Evidence.VERIFIED)
result = CachePurgeCoordinator(library).execute(CachePurgeRequest("request", targets, selection, [receipt], registry))
assert result.reported_bytes == 40 and result.decisions[0].outcome == PurgeOutcome.PURGED and not result.all_returned
unverified = CachePurgeReceipt("request", "undo", "editor", "g1", PurgeReceiptStatus.PURGED, 40,
    application_id="app", registry_lifetime="life", registry_revision=3)
result = CachePurgeCoordinator(library).execute(CachePurgeRequest("request", targets, selection, [unverified], registry))
assert result.decisions[0].outcome == PurgeOutcome.UNVERIFIED and not result.all_returned
try:
    CachePurgeCoordinator(library).execute(CachePurgeRequest("request", targets, selection,
        [CachePurgeReceipt("request", "undo", "editor", "stale", PurgeReceiptStatus.PURGED, 40,
            application_id="app", registry_lifetime="life", registry_revision=3)], registry))
except ResourceError:
    pass
else:
    raise AssertionError("stale purge receipt accepted")
assert module._native is None

unmeasured = CachePurgeReceipt("request", "clipboard", "shell", "g2", PurgeReceiptStatus.PURGED, detail="not measured",
    application_id="app", registry_lifetime="life", registry_revision=3, quiesced=True, remaining_units=0, release_evidence=Evidence.VERIFIED)
result = CachePurgeCoordinator(library).execute(CachePurgeRequest("request", targets, selection, [unmeasured], registry))
assert result.unmeasured_purges == 1 and result.decisions[1].detail == "not measured"
partial_failure = CachePurgeReceipt("request", "undo", "editor", "g1", PurgeReceiptStatus.FAILED, 23, "partially cleared",
    application_id="app", registry_lifetime="life", registry_revision=3)
result = CachePurgeCoordinator(library).execute(CachePurgeRequest("request", targets, selection, [partial_failure], registry))
assert result.decisions[0].outcome == PurgeOutcome.FAILED and result.decisions[0].reclaimed_bytes == 23 and result.reported_bytes == 23
assert result.completion == PurgeCompletion.FAILED and not result.all_returned
completed = [CachePurgeReceipt("request", t.target_id, t.owner_id, t.generation, PurgeReceiptStatus.PURGED,
    application_id="app", registry_lifetime="life", registry_revision=3, quiesced=True, remaining_units=0, release_evidence=Evidence.VERIFIED)
    for t in targets]
result = CachePurgeCoordinator(library).execute(CachePurgeRequest("request", targets, [], completed, registry))
assert result.all_returned and result.completion == PurgeCompletion.COMPLETE
assert all(not decision.force_stop_and_release and decision.requires_quiescence for decision in result.decisions)
try:
    bad = CachePurgeTarget("x", "o", "g", "cache", estimated_bytes=-1)
    CachePurgeCoordinator(library).execute(CachePurgeRequest("request", [bad], ["x"], registry=ResourceRegistrySnapshot("app", "life", 3, True, True, [bad])))
except ValueError:
    pass
else:
    raise AssertionError("negative bytes wrapped into unsigned input")
