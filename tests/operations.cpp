#include <iiResource/ResourceOperations.h>

#include <condition_variable>
#include <cstddef>
#include <cstdlib>
#include <future>
#include <iostream>
#include <limits>
#include <mutex>
#include <thread>
#include <vector>

using namespace ii::resource;
namespace {
void require(bool value, const char* message) {
    if (!value) { std::cerr << message << '\n'; std::exit(1); }
}
}

int main() {
    ExternalResourceObservation first{"obs-1", {"asset"}, {{}, "disk", {}, "/first", Availability::available}, Evidence::verified};
    ExternalResourceObservation second{"obs-2", {"asset"}, {LocationId{"location"}, "cloud", {}, "cloud:item", Availability::available}, Evidence::observed};
    ExternalResourceLocatorRequest lookup{{"asset"}, false, {first}};
    auto located = ExternalResourceLocator{}.execute(lookup);
    require(located && located->status == LocateStatus::verified && located->selectedIndex == 0 && located->candidateIndices.size() == 1,
            "verified external resource was not located");
    require(!first.location.id, "a locator must not create a location identity");
    lookup.observations.push_back(second);
    auto ambiguous = ExternalResourceLocator{}.execute(lookup);
    require(ambiguous && ambiguous->status == LocateStatus::ambiguous && !ambiguous->selectedIndex && ambiguous->candidateIndices.size() == 2,
            "multiple candidates were silently resolved");
    lookup.observations = {first}; lookup.observations[0].identityEvidence = Evidence::unknown;
    require(ExternalResourceLocator{}.execute(lookup)->status == LocateStatus::unknown, "unknown identity was treated as proven");
    lookup.searchComplete = true; lookup.observations[0].identityEvidence = Evidence::failed;
    require(ExternalResourceLocator{}.execute(lookup)->status == LocateStatus::unknown, "failed evidence was mistaken for absence");
    lookup.observations[0].resourceId = ResourceId{"different"}; lookup.observations[0].identityEvidence = Evidence::verified;
    require(ExternalResourceLocator{}.execute(lookup)->status == LocateStatus::not_found, "shared locator caused unrelated resource identity to merge");
    lookup.observations[0].identityEvidence = Evidence::observed;
    require(ExternalResourceLocator{}.execute(lookup)->status == LocateStatus::unknown, "unverified identity was used to prove absence");
    lookup.searchComplete = false;
    lookup.observations.clear();
    require(ExternalResourceLocator{}.execute(lookup)->status == LocateStatus::unknown, "partial search claimed absence");
    lookup.searchComplete = true;
    require(ExternalResourceLocator{}.execute(lookup)->status == LocateStatus::not_found, "complete empty search was not reported");
    first.location.availability = Availability::permission_denied; lookup.observations = {first};
    require(ExternalResourceLocator{}.execute(lookup)->status == LocateStatus::unavailable, "access failure was mistaken for absence");
    lookup.observations.push_back(first);
    require(!ExternalResourceLocator{}.execute(lookup), "duplicate observation identity accepted");

    LinkedResourceRevisionRequest revision{{"asset"}, RevisionId{"old"}, ResourceId{"asset"}, RevisionId{"new"},
        ExternalPresence::present, Availability::available, Evidence::observed, Evidence::verified, Evidence::verified, "source-life-a", 7};
    auto changed = LinkedResourceRevisionResolver{}.execute(revision);
    require(changed && changed->relation == RevisionRelation::changed && changed->event &&
        changed->event->reason == InvalidationReason::revision_changed && changed->event->sequence == 7 &&
        changed->event->evidence == Evidence::observed && validate(*changed->event) == Error::none,
        "revision change did not produce a lifetime-scoped event with conservative evidence");
    revision.observedRevision = RevisionId{"old"};
    auto unchanged = LinkedResourceRevisionResolver{}.execute(revision);
    require(unchanged && unchanged->relation == RevisionRelation::unchanged && !unchanged->event, "unchanged revision invalidated");
    revision.observedRevision = RevisionId{"new"}; revision.revisionEvidence = Evidence::unknown;
    require(LinkedResourceRevisionResolver{}.execute(revision)->relation == RevisionRelation::unknown, "unknown revision evidence became a change");
    revision.revisionEvidence = Evidence::verified; revision.observedResource = ResourceId{"different"};
    auto replaced = LinkedResourceRevisionResolver{}.execute(revision);
    require(replaced && replaced->relation == RevisionRelation::different_resource && replaced->event &&
        replaced->event->reason == InvalidationReason::identity_changed && !replaced->event->observedRevision &&
        replaced->event->observedResourceId == ResourceId{"different"}, "a different resource was rebound as a revision");
    revision.presence = ExternalPresence::missing; revision.observedResource.reset(); revision.observedRevision.reset();
    auto missing = LinkedResourceRevisionResolver{}.execute(revision);
    require(missing && missing->relation == RevisionRelation::missing && missing->event &&
        missing->event->reason == InvalidationReason::resource_missing, "observed absence was not reported");
    revision.availability = Availability::disconnected;
    auto disconnected = LinkedResourceRevisionResolver{}.execute(revision);
    require(disconnected && disconnected->relation == RevisionRelation::unavailable && !disconnected->event,
            "disconnected source was treated as a missing resource");
    revision.sequence = 0;
    require(!LinkedResourceRevisionResolver{}.execute(revision), "event without a lifetime sequence accepted");
    auto invalidEvent = *changed->event; invalidEvent.observedRevision = invalidEvent.previousRevision;
    require(validate(invalidEvent) != Error::none, "contradictory invalidation accepted");

    LinkedResourceRevisionRequest unversioned{{"asset"}, {}, ResourceId{"asset"}, {}, ExternalPresence::present,
        Availability::available, Evidence::observed, Evidence::verified, Evidence::unknown, "source-life-a", 8};
    unversioned.linkedEvidence = {Digest{"sha256", "old-hash", Evidence::verified},
        ObservedSize{100, Evidence::verified}, ObservedModifiedTime{10, "unix-ns:1ns", Evidence::verified}};
    unversioned.observedEvidence = {Digest{"sha256", "new-hash", Evidence::verified},
        ObservedSize{100, Evidence::verified}, ObservedModifiedTime{10, "unix-ns:1ns", Evidence::verified}};
    auto hashChanged = LinkedResourceRevisionResolver{}.execute(unversioned);
    require(hashChanged && hashChanged->relation == RevisionRelation::content_changed && hashChanged->event &&
        hashChanged->event->reason == InvalidationReason::content_changed && !hashChanged->event->observedRevision &&
        hashChanged->digestComparison == EvidenceComparison::different, "hash change required an invented revision ID");
    unversioned.observedEvidence.digest->value = "old-hash";
    auto hashMatches = LinkedResourceRevisionResolver{}.execute(unversioned);
    require(hashMatches && hashMatches->relation == RevisionRelation::digest_matches && !hashMatches->event &&
        hashMatches->digestComparison == EvidenceComparison::matches, "matching hashes were treated as revision identity");
    unversioned.observedEvidence.digest->algorithm = "different-algorithm";
    auto differentAlgorithm = LinkedResourceRevisionResolver{}.execute(unversioned);
    require(differentAlgorithm && differentAlgorithm->digestComparison == EvidenceComparison::incomparable &&
        differentAlgorithm->relation == RevisionRelation::metadata_matches && !differentAlgorithm->event,
        "different hash algorithms were treated as content change");
    unversioned.observedEvidence.digest->algorithm = "sha256";
    unversioned.observedEvidence.size->bytes = 101;
    auto metadataChanged = LinkedResourceRevisionResolver{}.execute(unversioned);
    require(metadataChanged && metadataChanged->relation == RevisionRelation::metadata_changed && metadataChanged->event &&
        metadataChanged->event->reason == InvalidationReason::metadata_changed && metadataChanged->digestComparison == EvidenceComparison::matches,
        "size change was not distinguished from content and revision identity");
    unversioned.linkedEvidence.digest.reset(); unversioned.observedEvidence.digest.reset();
    unversioned.observedEvidence.size->bytes = 100; unversioned.observedEvidence.modifiedTime->unixNanoseconds = 11;
    auto timeChanged = LinkedResourceRevisionResolver{}.execute(unversioned);
    require(timeChanged && timeChanged->relation == RevisionRelation::metadata_changed && timeChanged->modifiedTimeComparison == EvidenceComparison::different,
        "modified time change was not detected");
    unversioned.observedEvidence.modifiedTime->basis = "other-clock";
    auto incomparableTime = LinkedResourceRevisionResolver{}.execute(unversioned);
    require(incomparableTime && incomparableTime->modifiedTimeComparison == EvidenceComparison::incomparable &&
        incomparableTime->relation == RevisionRelation::metadata_matches && !incomparableTime->event,
        "incompatible time bases were compared or metadata was treated as proof of identical content");
    unversioned.linkedRevision = RevisionId{"same"}; unversioned.observedRevision = RevisionId{"same"};
    unversioned.revisionEvidence = Evidence::verified;
    unversioned.linkedEvidence.digest = Digest{"sha256", "old-hash", Evidence::verified};
    unversioned.observedEvidence.digest = Digest{"sha256", "new-hash", Evidence::verified};
    auto conflict = LinkedResourceRevisionResolver{}.execute(unversioned);
    require(conflict && conflict->relation == RevisionRelation::evidence_conflict && conflict->event &&
        conflict->event->reason == InvalidationReason::evidence_conflict && validate(*conflict->event) == Error::none,
        "a reused revision ID hid a digest conflict");
    unversioned.observedEvidence.modifiedTime->basis.clear();
    require(!LinkedResourceRevisionResolver{}.execute(unversioned), "timestamp without comparison basis accepted");
    unversioned.observedEvidence.modifiedTime->basis = "unix-ns:1ns";
    unversioned.presence = ExternalPresence::missing; unversioned.observedResource.reset(); unversioned.observedRevision.reset();
    require(!LinkedResourceRevisionResolver{}.execute(unversioned), "absent resource accepted with current file evidence");

    CachePurgeTarget undo{"undo", "editor", "gen-1", "history", {}, PurgeEligibility::permitted, 1024};
    CachePurgeTarget clipboard{"clipboard", "shell", "gen-2", "clipboard", {}, PurgeEligibility::protected_target, {}};
    CachePurgeTarget compute{"compute", "executor", "gen-3", "cpu-compute", {}, PurgeEligibility::in_use, {}};
    CachePurgeTarget memory{"memory", "allocator", "gen-4", "cpu-memory", {}, PurgeEligibility::unknown, 4096};
    CachePurgeTarget gpu{"gpu", "render", "gen-5", "gpu-memory", ResourceId{"asset"}, PurgeEligibility::in_use, 8192};
    ResourceRegistrySnapshot registry{"app-1", "registry-life", 7, true, true, {undo, clipboard, compute, memory, gpu}};
    CachePurgeRequest purge{"request-1", {}, {"undo"}, {}, registry};
    auto plan = CachePurgeCoordinator{}.execute(purge);
    require(plan && plan->decisions.size() == 5 && plan->completion == PurgeCompletion::in_progress &&
        !plan->allReturned && plan->reportedBytes == 0, "forced plan omitted registered resources");
    for (const auto& decision : plan->decisions)
        require(decision.outcome == PurgeOutcome::pending && decision.forceStopAndRelease && decision.requiresQuiescence,
            "force plan skipped a protected, in-use or unknown target");
    auto unsealed = purge; unsealed.registry.sealed = false;
    require(!CachePurgeCoordinator{}.execute(unsealed), "open registry accepted as a complete force-release snapshot");
    auto incomplete = purge; incomplete.registry.complete = false;
    require(!CachePurgeCoordinator{}.execute(incomplete), "incomplete registry accepted as all app resources");
    auto partialHint = purge; partialHint.targets = {undo};
    auto fromPartialHint = CachePurgeCoordinator{}.execute(partialHint);
    require(fromPartialHint && fromPartialHint->decisions.size() == registry.targets.size(),
        "partial legacy target list narrowed or prevented full cleanup");
    auto conflicting = purge; auto staleTarget = undo; staleTarget.generation = "stale"; conflicting.targets = {staleTarget};
    require(!CachePurgeCoordinator{}.execute(conflicting), "conflicting legacy target generation accepted");
    auto noSelection = purge; noSelection.selectedTargetIds.clear();
    auto everyTarget = CachePurgeCoordinator{}.execute(noSelection);
    require(everyTarget && everyTarget->decisions.size() == 5 && everyTarget->decisions[4].outcome == PurgeOutcome::pending,
        "empty or partial selection restricted forced cleanup");
    auto receiptFor = [&](const CachePurgeTarget& target, PurgeReceiptStatus status, std::optional<std::uint64_t> bytes) {
        return CachePurgeReceipt{"request-1", target.targetId, target.ownerId, target.generation, status, bytes, "",
            "app-1", "registry-life", 7, true, 0, Evidence::verified};
    };
    auto proofMissing = receiptFor(undo, PurgeReceiptStatus::purged, 512);
    proofMissing.releaseEvidence = Evidence::unknown;
    purge.receipts = {proofMissing};
    auto unverified = CachePurgeCoordinator{}.execute(purge);
    require(unverified && unverified->decisions[0].outcome == PurgeOutcome::unverified && !unverified->allReturned &&
        unverified->completion == PurgeCompletion::in_progress, "unverified release was reported as complete");
    auto stillRunning = receiptFor(compute, PurgeReceiptStatus::purged, {}); stillRunning.quiesced = false;
    purge.receipts = {stillRunning};
    auto runningResult = CachePurgeCoordinator{}.execute(purge);
    require(runningResult && runningResult->decisions[2].outcome == PurgeOutcome::unverified && !runningResult->allReturned,
        "active computation was treated as released");
    auto retained = receiptFor(memory, PurgeReceiptStatus::purged, 100); retained.remainingUnits = 1;
    purge.receipts = {retained};
    auto retainedResult = CachePurgeCoordinator{}.execute(purge);
    require(retainedResult && retainedResult->decisions[3].outcome == PurgeOutcome::failed &&
        retainedResult->completion == PurgeCompletion::failed && !retainedResult->allReturned, "retained memory was treated as released");
    purge.receipts = {receiptFor(undo, PurgeReceiptStatus::purged, 512)};
    auto partial = CachePurgeCoordinator{}.execute(purge);
    require(partial && partial->decisions[0].outcome == PurgeOutcome::purged && partial->reportedBytes == 512 &&
        partial->decisions[1].outcome == PurgeOutcome::pending && !partial->allReturned, "partial release was reported as complete");
    purge.receipts[0].generation = "stale";
    require(!CachePurgeCoordinator{}.execute(purge), "stale generation receipt accepted");
    purge.receipts[0].generation = "gen-1"; purge.receipts[0].registryRevision = 8;
    require(!CachePurgeCoordinator{}.execute(purge), "receipt from a different registry revision accepted");
    purge.receipts[0].registryRevision = 7; purge.receipts[0].applicationId = "other-app";
    require(!CachePurgeCoordinator{}.execute(purge), "receipt from a different application accepted");
    purge.receipts[0].applicationId = "app-1"; purge.receipts[0].registryLifetime = "stale-life";
    require(!CachePurgeCoordinator{}.execute(purge), "receipt from a different registry lifetime accepted");
    purge.receipts[0].registryLifetime = "registry-life"; purge.receipts.push_back(purge.receipts[0]);
    require(!CachePurgeCoordinator{}.execute(purge), "duplicate receipt accepted");
    purge.receipts.clear(); purge.selectedTargetIds = {"missing", "missing"};
    auto ignoredSelection = CachePurgeCoordinator{}.execute(purge);
    require(ignoredSelection && ignoredSelection->decisions.size() == registry.targets.size(),
        "legacy selection hints prevented full cleanup");
    purge.selectedTargetIds.clear();
    purge.receipts = {receiptFor(clipboard, PurgeReceiptStatus::purged, {})}; purge.receipts[0].detail = "size unavailable";
    auto unmeasured = CachePurgeCoordinator{}.execute(purge);
    require(unmeasured && unmeasured->unmeasuredPurges == 1 && unmeasured->decisions[1].detail == "size unavailable", "unknown reclaimed size was hidden");
    purge.receipts = {receiptFor(undo, PurgeReceiptStatus::failed, 23)}; purge.receipts[0].detail = "partially cleared";
    auto partialFailure = CachePurgeCoordinator{}.execute(purge);
    require(partialFailure && partialFailure->decisions[0].outcome == PurgeOutcome::failed &&
        partialFailure->decisions[0].reclaimedBytes == 23 && partialFailure->reportedBytes == 23 &&
        partialFailure->completion == PurgeCompletion::failed, "failed release lost reported partial progress");
    purge.receipts[0].reclaimedBytes.reset();
    auto failureWithoutSize = CachePurgeCoordinator{}.execute(purge);
    require(failureWithoutSize && failureWithoutSize->unmeasuredPurges == 1, "failed release with unmeasured effects was treated as zero");
    purge.receipts = {receiptFor(undo, PurgeReceiptStatus::purged, std::numeric_limits<std::uint64_t>::max()),
                      receiptFor(clipboard, PurgeReceiptStatus::purged, 1)};
    require(!CachePurgeCoordinator{}.execute(purge), "reclaimed-byte total overflow accepted");
    purge.receipts.clear();
    for (const auto& target : purge.registry.targets) purge.receipts.push_back(receiptFor(target, PurgeReceiptStatus::purged, {}));
    auto complete = CachePurgeCoordinator{}.execute(purge);
    require(complete && complete->completion == PurgeCompletion::complete && complete->allReturned,
        "all owner-verified registered resources did not complete");
    for (const auto& decision : complete->decisions)
        require(!decision.forceStopAndRelease && decision.requiresQuiescence,
            "verified releases were issued again as outstanding commands");
    auto emptySnapshot = registry; emptySnapshot.targets.clear();
    CachePurgeRequest emptyRegistry{"empty", {}, {}, {}, emptySnapshot};
    auto emptyResult = CachePurgeCoordinator{}.execute(emptyRegistry);
    require(emptyResult && emptyResult->allReturned && emptyResult->completion == PurgeCompletion::complete,
        "sealed empty registry did not complete");

    // A host fixture owns the real resources and interprets the returned
    // directives; the coordinator has no authority to call resource owners.
    std::mutex mutex;
    std::condition_variable wake;
    bool stop = false;
    std::promise<void> started;
    auto startedFuture = started.get_future();
    std::thread computation([&] {
        started.set_value();
        std::unique_lock lock(mutex);
        wake.wait(lock, [&] { return stop; });
    });
    startedFuture.wait();
    std::vector<std::byte> allocation(4096);
    ResourceRegistrySnapshot fixtureRegistry{"fixture", "fixture-life", 1, true, true, {compute, memory}};
    CachePurgeRequest fixtureRequest{"fixture-request", {}, {}, {}, fixtureRegistry};
    auto fixturePlan = CachePurgeCoordinator{}.execute(fixtureRequest);
    require(fixturePlan && fixturePlan->decisions.size() == 2 && fixturePlan->decisions[0].forceStopAndRelease &&
        fixturePlan->decisions[1].forceStopAndRelease, "host fixture did not receive all force directives");
    {
        std::lock_guard lock(mutex);
        stop = true;
    }
    wake.notify_one();
    computation.join();
    std::vector<std::byte>().swap(allocation);
    require(!computation.joinable() && allocation.empty() && allocation.capacity() == 0,
        "host fixture did not stop computation and release its allocation");
    for (const auto& target : fixtureRegistry.targets) {
        fixtureRequest.receipts.push_back({"fixture-request", target.targetId, target.ownerId, target.generation,
            PurgeReceiptStatus::purged, {}, "", "fixture", "fixture-life", 1, true, 0, Evidence::verified});
    }
    auto fixtureComplete = CachePurgeCoordinator{}.execute(fixtureRequest);
    require(fixtureComplete && fixtureComplete->allReturned && fixtureComplete->completion == PurgeCompletion::complete,
        "verified host fixture did not complete after actually releasing its resources");
    const ExternalResourceLocator locator;
    const ExternalResourceLocatorRequest concurrentLookup{{"asset"}, false, {second}};
    auto worker = [&] {
        for (int i = 0; i < 100; ++i) {
            auto value = locator.execute(concurrentLookup);
            if (!value || value->status != LocateStatus::observed || value->selectedIndex != 0) return false;
        }
        return true;
    };
    auto firstThread = std::async(std::launch::async, worker);
    auto secondThread = std::async(std::launch::async, worker);
    require(worker() && firstThread.get() && secondThread.get(), "independent concurrent calls interfered");
    return 0;
}
