#include "ResourceOperations.h"

#include <algorithm>
#include <limits>
#include <unordered_map>
#include <unordered_set>

namespace ii::resource {
namespace {
// All helpers operate on caller-supplied values and have no external authority.
bool text(const std::string& value) noexcept { return !value.empty() && value.find('\0') == std::string::npos; }
bool optionalText(const std::string& value) noexcept { return value.find('\0') == std::string::npos; }
template<class Tag> bool id(const Id<Tag>& value) noexcept { return text(value.value); }
template<class Tag> bool id(const std::optional<Id<Tag>>& value) noexcept { return !value || id(*value); }
bool evidence(Evidence value) noexcept {
    switch (value) { case Evidence::unknown: case Evidence::observed: case Evidence::verified: case Evidence::failed: return true; }
    return false;
}
bool positive(Evidence value) noexcept { return value == Evidence::observed || value == Evidence::verified; }
Evidence weakest(Evidence a, Evidence b) noexcept {
    return a == Evidence::verified && b == Evidence::verified ? Evidence::verified : Evidence::observed;
}
bool availability(Availability value) noexcept {
    switch (value) { case Availability::unknown: case Availability::available: case Availability::disconnected:
        case Availability::permission_denied: case Availability::error: return true; }
    return false;
}
bool presence(ExternalPresence value) noexcept {
    switch (value) { case ExternalPresence::unknown: case ExternalPresence::present: case ExternalPresence::missing: return true; }
    return false;
}
bool eligibility(PurgeEligibility value) noexcept {
    switch (value) { case PurgeEligibility::unknown: case PurgeEligibility::permitted: case PurgeEligibility::in_use:
        case PurgeEligibility::protected_target: return true; }
    return false;
}
bool receiptStatus(PurgeReceiptStatus value) noexcept {
    switch (value) { case PurgeReceiptStatus::purged: case PurgeReceiptStatus::already_absent: case PurgeReceiptStatus::failed: return true; }
    return false;
}
// Validate evidence independently of whether the source is currently reachable.
Error versionEvidence(const ResourceVersionEvidence& value) noexcept {
    if (value.digest) {
        if (!text(value.digest->algorithm) || !text(value.digest->value)) return Error::invalid_digest;
        if (!evidence(value.digest->evidence)) return Error::invalid_state;
    }
    if (value.size && !evidence(value.size->evidence)) return Error::invalid_state;
    if (value.modifiedTime && (!text(value.modifiedTime->basis) || !evidence(value.modifiedTime->evidence))) return Error::invalid_request;
    return Error::none;
}
// Each matching observation is qualified by its own evidence and comparison basis.
EvidenceComparison compareDigest(const std::optional<Digest>& a, const std::optional<Digest>& b) noexcept {
    if (!a || !b || !positive(a->evidence) || !positive(b->evidence)) return EvidenceComparison::unknown;
    if (a->algorithm != b->algorithm) return EvidenceComparison::incomparable;
    return a->value == b->value ? EvidenceComparison::matches : EvidenceComparison::different;
}
EvidenceComparison compareSize(const std::optional<ObservedSize>& a, const std::optional<ObservedSize>& b) noexcept {
    if (!a || !b || !positive(a->evidence) || !positive(b->evidence)) return EvidenceComparison::unknown;
    return a->bytes == b->bytes ? EvidenceComparison::matches : EvidenceComparison::different;
}
EvidenceComparison compareTime(const std::optional<ObservedModifiedTime>& a, const std::optional<ObservedModifiedTime>& b) noexcept {
    if (!a || !b || !positive(a->evidence) || !positive(b->evidence)) return EvidenceComparison::unknown;
    if (a->basis != b->basis) return EvidenceComparison::incomparable;
    return a->unixNanoseconds == b->unixNanoseconds ? EvidenceComparison::matches : EvidenceComparison::different;
}
}

OperationResult<ExternalResourceLocatorResult> ExternalResourceLocator::execute(const ExternalResourceLocatorRequest& request) const {
    if (!id(request.resourceId)) return std::unexpected(Error::missing_resource_id);
    std::unordered_set<std::string> observations;
    ExternalResourceLocatorResult result;
    bool uncertain = false, inaccessible = false;
    for (std::size_t i = 0; i < request.observations.size(); ++i) {
        const auto& observation = request.observations[i];
        if (!text(observation.observationId) || !id(observation.resourceId)) return std::unexpected(Error::invalid_text);
        if (!observations.insert(observation.observationId).second) return std::unexpected(Error::duplicate_observation);
        if (!evidence(observation.identityEvidence)) return std::unexpected(Error::invalid_state);
        if (const auto error = validate(observation.location); error != Error::none) return std::unexpected(error);
        // A failed or absent identity check cannot rule out a matching resource.
        if (!positive(observation.identityEvidence)) { uncertain = true; continue; }
        if (observation.resourceId != request.resourceId) {
            // A merely reported different ID is not conclusive evidence of absence.
            if (observation.identityEvidence != Evidence::verified) uncertain = true;
            continue;
        }
        switch (observation.location.availability) {
        case Availability::available: result.candidateIndices.push_back(i); break;
        case Availability::unknown: uncertain = true; break;
        case Availability::disconnected: case Availability::permission_denied: case Availability::error: inaccessible = true; break;
        }
    }
    if (result.candidateIndices.size() > 1) result.status = LocateStatus::ambiguous;
    else if (result.candidateIndices.size() == 1) {
        result.selectedIndex = result.candidateIndices.front();
        result.status = request.observations[*result.selectedIndex].identityEvidence == Evidence::verified ? LocateStatus::verified : LocateStatus::observed;
    } else if (uncertain) result.status = LocateStatus::unknown;
    else if (inaccessible) result.status = LocateStatus::unavailable;
    else if (request.searchComplete) result.status = LocateStatus::not_found;
    return result;
}

Error validate(const ResourceInvalidationEvent& value) noexcept {
    if (!id(value.resourceId)) return Error::missing_resource_id;
    if (!text(value.sourceLifetime) || !value.sequence || !id(value.previousRevision) || !id(value.observedRevision) || !id(value.observedResourceId))
        return Error::invalid_request;
    if (!positive(value.evidence)) return Error::invalid_state;
    switch (value.reason) {
    case InvalidationReason::revision_changed:
        if (!value.previousRevision || !value.observedRevision || *value.previousRevision == *value.observedRevision ||
            (value.observedResourceId && *value.observedResourceId != value.resourceId)) return Error::invalid_request;
        break;
    case InvalidationReason::resource_missing:
        if (value.observedRevision || value.observedResourceId) return Error::invalid_request;
        break;
    case InvalidationReason::identity_changed:
        if (!value.observedResourceId || *value.observedResourceId == value.resourceId || value.observedRevision) return Error::invalid_request;
        break;
    case InvalidationReason::content_changed:
        if ((value.observedResourceId && *value.observedResourceId != value.resourceId) ||
            (value.previousRevision && value.observedRevision && *value.previousRevision == *value.observedRevision)) return Error::invalid_request;
        break;
    case InvalidationReason::metadata_changed: case InvalidationReason::evidence_conflict:
        if (value.observedResourceId && *value.observedResourceId != value.resourceId) return Error::invalid_request;
        break;
    default: return Error::invalid_state;
    }
    return Error::none;
}

OperationResult<LinkedResourceRevisionResult> LinkedResourceRevisionResolver::execute(const LinkedResourceRevisionRequest& request) const {
    if (!id(request.resourceId)) return std::unexpected(Error::missing_resource_id);
    if (!id(request.linkedRevision) || !id(request.observedResource) || !id(request.observedRevision) ||
        !text(request.sourceLifetime) || !request.sequence) return std::unexpected(Error::invalid_request);
    if (!presence(request.presence) || !availability(request.availability) || !evidence(request.presenceEvidence) ||
        !evidence(request.identityEvidence) || !evidence(request.revisionEvidence)) return std::unexpected(Error::invalid_state);
    if (const auto error = versionEvidence(request.linkedEvidence); error != Error::none) return std::unexpected(error);
    if (const auto error = versionEvidence(request.observedEvidence); error != Error::none) return std::unexpected(error);
    if (request.presence == ExternalPresence::missing && (request.observedResource || request.observedRevision ||
        request.observedEvidence.digest || request.observedEvidence.size || request.observedEvidence.modifiedTime))
        return std::unexpected(Error::invalid_request);
    LinkedResourceRevisionResult result;
    if (request.availability == Availability::disconnected || request.availability == Availability::permission_denied || request.availability == Availability::error) {
        result.relation = RevisionRelation::unavailable;
        return result;
    }
    if (request.availability != Availability::available || request.presence == ExternalPresence::unknown || !positive(request.presenceEvidence)) return result;
    if (request.presence == ExternalPresence::missing) {
        result.relation = RevisionRelation::missing;
        result.evidence = request.presenceEvidence;
        result.event = ResourceInvalidationEvent{request.resourceId, request.sourceLifetime, request.sequence,
            InvalidationReason::resource_missing, request.linkedRevision, {}, {}, result.evidence};
        return result;
    }
    if (!request.observedResource || !positive(request.identityEvidence)) return result;
    auto identityEvidence = weakest(request.presenceEvidence, request.identityEvidence);
    if (*request.observedResource != request.resourceId) {
        result.relation = RevisionRelation::different_resource;
        result.evidence = identityEvidence;
        result.event = ResourceInvalidationEvent{request.resourceId, request.sourceLifetime, request.sequence,
            InvalidationReason::identity_changed, request.linkedRevision, {}, request.observedResource, result.evidence};
        return result;
    }
    const auto& before = request.linkedEvidence;
    const auto& after = request.observedEvidence;
    result.digestComparison = compareDigest(before.digest, after.digest);
    result.sizeComparison = compareSize(before.size, after.size);
    result.modifiedTimeComparison = compareTime(before.modifiedTime, after.modifiedTime);
    const bool idsComparable = request.linkedRevision && request.observedRevision && positive(request.revisionEvidence);
    const bool idsMatch = idsComparable && *request.linkedRevision == *request.observedRevision;
    const auto observedRevision = positive(request.revisionEvidence) ? request.observedRevision : std::nullopt;
    const auto hashEvidence = [&] {
        return weakest(identityEvidence, weakest(before.digest->evidence, after.digest->evidence));
    };
    const auto makeEvent = [&](InvalidationReason reason) {
        result.event = ResourceInvalidationEvent{request.resourceId, request.sourceLifetime, request.sequence, reason,
            request.linkedRevision, observedRevision, request.observedResource, result.evidence};
    };
    if (idsMatch && result.digestComparison == EvidenceComparison::different) {
        result.relation = RevisionRelation::evidence_conflict;
        result.evidence = weakest(hashEvidence(), request.revisionEvidence);
        makeEvent(InvalidationReason::evidence_conflict);
        return result;
    }
    if (idsComparable && !idsMatch) {
        result.relation = RevisionRelation::changed;
        result.evidence = weakest(identityEvidence, request.revisionEvidence);
        makeEvent(InvalidationReason::revision_changed);
        return result;
    }
    if (result.digestComparison == EvidenceComparison::different) {
        result.relation = RevisionRelation::content_changed;
        result.evidence = hashEvidence();
        makeEvent(InvalidationReason::content_changed);
        return result;
    }
    Evidence metadataEvidence = Evidence::unknown;
    const auto combineMetadata = [&](EvidenceComparison comparison, Evidence a, Evidence b, EvidenceComparison wanted) {
        if (comparison != wanted) return;
        const auto pair = weakest(a, b);
        metadataEvidence = metadataEvidence == Evidence::unknown ? pair : weakest(metadataEvidence, pair);
    };
    if (result.sizeComparison == EvidenceComparison::different)
        combineMetadata(result.sizeComparison, before.size->evidence, after.size->evidence, EvidenceComparison::different);
    if (result.modifiedTimeComparison == EvidenceComparison::different)
        combineMetadata(result.modifiedTimeComparison, before.modifiedTime->evidence, after.modifiedTime->evidence, EvidenceComparison::different);
    if (metadataEvidence != Evidence::unknown) {
        result.relation = RevisionRelation::metadata_changed;
        result.evidence = weakest(identityEvidence, metadataEvidence);
        makeEvent(InvalidationReason::metadata_changed);
        return result;
    }
    if (idsMatch) {
        result.relation = RevisionRelation::unchanged;
        result.evidence = weakest(identityEvidence, request.revisionEvidence);
        return result;
    }
    if (result.digestComparison == EvidenceComparison::matches) {
        result.relation = RevisionRelation::digest_matches;
        result.evidence = hashEvidence();
        return result;
    }
    if (result.sizeComparison == EvidenceComparison::matches)
        combineMetadata(result.sizeComparison, before.size->evidence, after.size->evidence, EvidenceComparison::matches);
    if (result.modifiedTimeComparison == EvidenceComparison::matches)
        combineMetadata(result.modifiedTimeComparison, before.modifiedTime->evidence, after.modifiedTime->evidence, EvidenceComparison::matches);
    if (metadataEvidence != Evidence::unknown) {
        result.relation = RevisionRelation::metadata_matches;
        result.evidence = weakest(identityEvidence, metadataEvidence);
    }
    return result;
}

namespace {
// Both public operations share the same complete-inventory and evidence
// validation. `selectedOnly` changes only the explicit authority scope; no
// resource is touched and no caller-owned state is retained or modified.
OperationResult<CachePurgeResult> coordinatePurge(const CachePurgeRequest& request, bool selectedOnly) {
    // Only the host can attest completeness and keep registration sealed. The
    // snapshot inventory is the sole source of targets for this request.
    const auto& registry = request.registry;
    if (!text(request.requestId) || !text(registry.applicationId) || !text(registry.lifetime) || !registry.revision)
        return std::unexpected(Error::invalid_request);
    if (!registry.sealed) return std::unexpected(Error::registry_unsealed);
    if (!registry.complete) return std::unexpected(Error::registry_incomplete);
    const auto& targets = registry.targets;
    std::unordered_map<std::string, std::size_t> indices;
    CachePurgeResult result;
    result.decisions.reserve(targets.size());
    for (std::size_t i = 0; i < targets.size(); ++i) {
        const auto& target = targets[i];
        if (!text(target.targetId) || !text(target.ownerId) || !text(target.generation) || !text(target.category) || !id(target.resourceId))
            return std::unexpected(Error::invalid_text);
        if (!eligibility(target.eligibility)) return std::unexpected(Error::invalid_state);
        if (!indices.emplace(target.targetId, i).second) return std::unexpected(Error::duplicate_target);
        // The full operation keeps its existing force-release semantics. The
        // scoped operation grants authority only after validating selection.
        result.decisions.push_back({target.targetId, selectedOnly ? PurgeOutcome::not_selected : PurgeOutcome::pending,
                                    {}, {}, !selectedOnly, !selectedOnly, {}, Evidence::unknown});
    }
    // A legacy partial inventory is a hint, not a filter. Conflicting targets
    // still invalidate the attested snapshot rather than concealing a resource.
    for (const auto& hint : request.targets) {
        const auto it = indices.find(hint.targetId);
        if (it == indices.end() || !(hint == targets[it->second])) return std::unexpected(Error::invalid_request);
    }
    if (selectedOnly) {
        if (request.selectedTargetIds.empty()) return std::unexpected(Error::invalid_request);
        std::unordered_set<std::string> selected;
        for (const auto& targetId : request.selectedTargetIds) {
            const auto it = indices.find(targetId);
            if (it == indices.end()) return std::unexpected(Error::invalid_request);
            if (!selected.insert(targetId).second) return std::unexpected(Error::duplicate_selection);
            auto& decision = result.decisions[it->second];
            const auto permission = targets[it->second].eligibility;
            if (permission == PurgeEligibility::permitted) {
                decision.outcome = PurgeOutcome::pending;
                decision.forceStopAndRelease = true;
                decision.requiresQuiescence = true;
            } else {
                // Selection alone is not authority to override an owner's
                // protection, active work or unknown eligibility.
                decision.outcome = permission == PurgeEligibility::unknown ? PurgeOutcome::unknown : PurgeOutcome::blocked;
            }
        }
    }
    // Selection is deliberately ignored: even stale or duplicate hints must
    // not prevent a valid complete registry from being processed in full.
    std::unordered_set<std::string> received;
    for (const auto& receipt : request.receipts) {
        if (!text(receipt.requestId) || !text(receipt.targetId) || !text(receipt.ownerId) || !text(receipt.generation) ||
            !optionalText(receipt.detail) || !receiptStatus(receipt.status) || !evidence(receipt.releaseEvidence) ||
            receipt.requestId != request.requestId || !indices.contains(receipt.targetId)) return std::unexpected(Error::invalid_receipt);
        if (!received.insert(receipt.targetId).second) return std::unexpected(Error::invalid_receipt);
        const auto i = indices.at(receipt.targetId);
        if (selectedOnly && result.decisions[i].outcome != PurgeOutcome::pending)
            return std::unexpected(Error::invalid_receipt);
        const auto& target = targets[i];
        if (target.ownerId != receipt.ownerId) return std::unexpected(Error::invalid_receipt);
        if (target.generation != receipt.generation) return std::unexpected(Error::stale_generation);
        if (receipt.applicationId != registry.applicationId || receipt.registryLifetime != registry.lifetime ||
            receipt.registryRevision != registry.revision) return std::unexpected(Error::registry_mismatch);
        if (receipt.status == PurgeReceiptStatus::already_absent && receipt.reclaimedBytes) return std::unexpected(Error::invalid_receipt);
        auto& decision = result.decisions[i];
        decision.detail = receipt.detail;
        decision.remainingUnits = receipt.remainingUnits;
        decision.releaseEvidence = receipt.releaseEvidence;
        if (receipt.status == PurgeReceiptStatus::purged || receipt.status == PurgeReceiptStatus::failed) {
            decision.reclaimedBytes = receipt.reclaimedBytes;
            if (!receipt.reclaimedBytes) ++result.unmeasuredPurges;
            else {
                if (*receipt.reclaimedBytes > std::numeric_limits<std::uint64_t>::max() - result.reportedBytes) return std::unexpected(Error::size_overflow);
                result.reportedBytes += *receipt.reclaimedBytes;
            }
        }
        if (receipt.status == PurgeReceiptStatus::failed || (receipt.remainingUnits && *receipt.remainingUnits != 0)) {
            decision.outcome = PurgeOutcome::failed;
        } else if (!receipt.quiesced || !receipt.remainingUnits || receipt.releaseEvidence != Evidence::verified) {
            // A success label is not proof of stopped work or returned memory/handles.
            decision.outcome = PurgeOutcome::unverified;
        } else {
            decision.outcome = receipt.status == PurgeReceiptStatus::purged ? PurgeOutcome::purged : PurgeOutcome::already_absent;
            // A verified, completed target must not be dispatched again when
            // the host reconciles the same snapshot and partial results.
            decision.forceStopAndRelease = false;
        }
    }
    const bool anyFailure = std::any_of(result.decisions.begin(), result.decisions.end(), [](const auto& decision) {
        return decision.outcome == PurgeOutcome::failed;
    });
    result.allReturned = std::all_of(result.decisions.begin(), result.decisions.end(), [selectedOnly](const auto& decision) {
        return (selectedOnly && decision.outcome == PurgeOutcome::not_selected) ||
               decision.outcome == PurgeOutcome::purged || decision.outcome == PurgeOutcome::already_absent;
    });
    result.completion = anyFailure ? PurgeCompletion::failed : result.allReturned ? PurgeCompletion::complete : PurgeCompletion::in_progress;
    return result;
}
} // namespace

OperationResult<CachePurgeResult> CachePurgeCoordinator::execute(const CachePurgeRequest& request) const {
    return coordinatePurge(request, false);
}

OperationResult<CachePurgeResult> SelectedPurgeCoordinator::execute(const CachePurgeRequest& request) const {
    return coordinatePurge(request, true);
}
} // namespace ii::resource
