#pragma once

#include "Resource.h"
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <vector>

namespace ii::resource {

/// All new execution objects return either an independent value or a structural error.
/// They retain no references and perform no I/O or externally visible mutation.
template<class T> using OperationResult = std::expected<T, Error>;

/// One caller-supplied observation; the observation identity is not a locator.
/// `resourceId` is the identity reported by the observer and `identityEvidence`
/// records its confidence. A location alone never proves existence or identity.
struct ExternalResourceObservation final {
    std::string observationId;
    ResourceId resourceId;
    Location location;
    Evidence identityEvidence = Evidence::unknown;
};

/// Identity confidence and search outcome; not_found applies only to the supplied scope.
enum class LocateStatus { unknown, verified, observed, ambiguous, unavailable, not_found };
/// `searchComplete` applies only to the caller's explicit search scope.
struct ExternalResourceLocatorRequest final {
    ResourceId resourceId;
    bool searchComplete = false;
    std::vector<ExternalResourceObservation> observations;
};
/// Candidate indices refer to the request's observations and retain their order.
/// A selected index is returned only for one positively identified available candidate.
struct ExternalResourceLocatorResult final {
    LocateStatus status = LocateStatus::unknown;
    std::vector<std::size_t> candidateIndices;
    std::optional<std::size_t> selectedIndex;
};
/// Selects from explicit observations; it never scans a filesystem or network.
/// Instances have no state and independent calls are safe on separate threads.
class ExternalResourceLocator final {
public:
    /// Rejects malformed or duplicate observations; incomplete evidence stays unknown.
    [[nodiscard]] OperationResult<ExternalResourceLocatorResult> execute(const ExternalResourceLocatorRequest&) const;
};

/// The source reports presence separately from its own availability.
enum class ExternalPresence { unknown, present, missing };
/// Metadata/content matches do not assert that two revision identities are equal.
enum class RevisionRelation { unknown, unchanged, changed, missing, unavailable, different_resource,
    content_changed, metadata_changed, digest_matches, metadata_matches, evidence_conflict };
/// Comparison of explicit observations. Different algorithms/time bases are incomparable.
enum class EvidenceComparison { unknown, matches, different, incomparable };
/// Identifies why a host may invalidate dependent state.
enum class InvalidationReason { revision_changed, resource_missing, identity_changed,
    content_changed, metadata_changed, evidence_conflict };

/// Byte count from the host; evidence is never upgraded by the resolver.
struct ObservedSize final { std::uint64_t bytes = 0; Evidence evidence = Evidence::unknown; };
/// Signed Unix nanoseconds and an explicit comparison basis including clock
/// and precision. Different bases are not compared, even if numbers match.
struct ObservedModifiedTime final {
    std::int64_t unixNanoseconds = 0;
    std::string basis;
    Evidence evidence = Evidence::unknown;
};
/// Optional observations of the same resource. A digest is evidence, not an ID;
/// equal metadata never proves that bytes or revision identities are equal.
struct ResourceVersionEvidence final {
    std::optional<Digest> digest;
    std::optional<ObservedSize> size;
    std::optional<ObservedModifiedTime> modifiedTime;
};

/// Immutable notification data owned by the recipient. `sourceLifetime` is an
/// opaque host-issued connection epoch and `sequence` is positive within it.
/// The host delivers events, detects gaps, and re-queries after a gap or new epoch.
/// Evidence denotes the weakest supporting observation, not implied verification.
struct ResourceInvalidationEvent final {
    ResourceId resourceId;
    std::string sourceLifetime;
    std::uint64_t sequence = 0;
    InvalidationReason reason = InvalidationReason::revision_changed;
    std::optional<RevisionId> previousRevision;
    std::optional<RevisionId> observedRevision;
    std::optional<ResourceId> observedResourceId;
    Evidence evidence = Evidence::unknown;
};
/// Validates internal consistency only; does not establish event origin or ordering.
[[nodiscard]] Error validate(const ResourceInvalidationEvent&) noexcept;

/// Explicit observation of one linked resource. Missing IDs and weak evidence
/// remain unknown; unavailable is distinct from a confirmed missing resource.
struct LinkedResourceRevisionRequest final {
    ResourceId resourceId;
    std::optional<RevisionId> linkedRevision;
    std::optional<ResourceId> observedResource;
    std::optional<RevisionId> observedRevision;
    ExternalPresence presence = ExternalPresence::unknown;
    Availability availability = Availability::unknown;
    Evidence presenceEvidence = Evidence::unknown;
    Evidence identityEvidence = Evidence::unknown;
    Evidence revisionEvidence = Evidence::unknown;
    std::string sourceLifetime;
    std::uint64_t sequence = 0;
    ResourceVersionEvidence linkedEvidence;
    ResourceVersionEvidence observedEvidence;
};
/// Comparison output; an event is present only for an actionable change or conflict.
struct LinkedResourceRevisionResult final {
    RevisionRelation relation = RevisionRelation::unknown;
    Evidence evidence = Evidence::unknown;
    std::optional<ResourceInvalidationEvent> event;
    EvidenceComparison digestComparison = EvidenceComparison::unknown;
    EvidenceComparison sizeComparison = EvidenceComparison::unknown;
    EvidenceComparison modifiedTimeComparison = EvidenceComparison::unknown;
};
/// Compares caller-owned observations without reading, writing, or rebinding a resource.
class LinkedResourceRevisionResolver final {
public:
    /// Returns an event for an evidenced change, absence or different resource.
    /// Inaccessible and insufficiently evidenced observations never imply deletion.
    [[nodiscard]] OperationResult<LinkedResourceRevisionResult> execute(const LinkedResourceRevisionRequest&) const;
};

/// The owner reports the target state. Forced cleanup does not skip any state.
enum class PurgeEligibility { unknown, permitted, in_use, protected_target };
/// An owner may report a completed removal, an absent target, or partial failure.
enum class PurgeReceiptStatus { purged, already_absent, failed };
/// Full forced requests emit pending, purged, already_absent, failed or
/// unverified outcomes. Selected requests also use not_selected, blocked and
/// unknown without authorizing a release of those targets.
enum class PurgeOutcome { not_selected, pending, blocked, unknown, purged, already_absent, failed, unverified };
/// Completion requires verified release of every target within the operation's
/// scope: all registered targets for full purge, selected targets for selection.
enum class PurgeCompletion { in_progress, complete, failed };

/// A temporary target explicitly registered by its owner. `category` is an
/// extensible caller-defined label, including cache, history or clipboard.
/// `generation` is an opaque owner-issued lifetime token; optional resource
/// identity and estimated size are never inferred from the target or category.
struct CachePurgeTarget final {
    std::string targetId, ownerId, generation, category;
    std::optional<ResourceId> resourceId;
    PurgeEligibility eligibility = PurgeEligibility::unknown;
    std::optional<std::uint64_t> estimatedBytes;
    /// Value comparison for detecting a conflicting legacy target list.
    bool operator==(const CachePurgeTarget&) const = default;
};

/// The host owns the complete target inventory and prevents new registrations
/// while this snapshot is sealed. Its lifetime and positive revision bind all
/// subsequent receipts to the same app registry. These fields are attestations;
/// iiResource cannot inspect resources that the host omitted from the list.
struct ResourceRegistrySnapshot final {
    std::string applicationId, lifetime;
    std::uint64_t revision = 0;
    bool sealed = false;
    bool complete = false;
    std::vector<CachePurgeTarget> targets;
};
/// A result reported by the target owner after its own generation check and action.
/// A purged or failed attempt may report partial bytes or omit an unknown count.
/// `quiesced` means the owner has stopped new and running work on this target;
/// `remainingUnits == 0` and verified evidence attest all of its resources
/// were released. The host owns the evidence and must keep it valid throughout
/// reconciliation; missing evidence never implies release.
struct CachePurgeReceipt final {
    std::string requestId, targetId, ownerId, generation;
    PurgeReceiptStatus status = PurgeReceiptStatus::failed;
    std::optional<std::uint64_t> reclaimedBytes;
    std::string detail;
    std::string applicationId, registryLifetime;
    std::uint64_t registryRevision = 0;
    bool quiesced = false;
    std::optional<std::uint64_t> remainingUnits;
    Evidence releaseEvidence = Evidence::unknown;
};
/// The host supplies the same sealed, complete registry snapshot to either
/// coordinator. `targets` is a legacy hint and must agree with the inventory.
/// Full purge ignores `selectedTargetIds` and always covers the whole registry;
/// selected purge requires explicit unique IDs and only covers those targets.
/// For reconciliation supply the original snapshot and owner receipts.
struct CachePurgeRequest final {
    std::string requestId;
    std::vector<CachePurgeTarget> targets;
    std::vector<std::string> selectedTargetIds;
    std::vector<CachePurgeReceipt> receipts;
    ResourceRegistrySnapshot registry;
};
/// One target's independent decision; detail is an owner-supplied diagnostic.
/// `forceStopAndRelease` is an outstanding command to the host and becomes
/// false only after verified success; `requiresQuiescence` records the rule.
struct CachePurgeDecision final {
    std::string targetId;
    PurgeOutcome outcome = PurgeOutcome::not_selected;
    std::optional<std::uint64_t> reclaimedBytes;
    std::string detail;
    bool forceStopAndRelease = false;
    bool requiresQuiescence = false;
    std::optional<std::uint64_t> remainingUnits;
    Evidence releaseEvidence = Evidence::unknown;
};
/// `reportedBytes` totals known owner reports, including partially failed work;
/// `unmeasuredPurges` counts purged/failed attempts with no measurement.
/// Pending, blocked, unknown, unverified or failed targets within the chosen
/// operation scope cannot make `allReturned` true. Unselected targets do not
/// affect the completion of a selected purge.
struct CachePurgeResult final {
    std::vector<CachePurgeDecision> decisions;
    std::uint64_t reportedBytes = 0;
    std::size_t unmeasuredPurges = 0;
    PurgeCompletion completion = PurgeCompletion::in_progress;
    bool allReturned = false;
};
/// Forces a stop-and-release plan for every registered target, then reconciles
/// owner receipts. Owners and the external orchestrator execute these commands.
class CachePurgeCoordinator final {
public:
    /// Rejects duplicate IDs, conflicting inventories, stale receipts and size
    /// overflow. Reads only the caller's immutable inputs and returns a new
    /// value; no resources are accessed and concurrent calls are independent.
    [[nodiscard]] OperationResult<CachePurgeResult> execute(const CachePurgeRequest&) const;
};

/// Plans release only for explicitly selected targets from a sealed, complete
/// application registry. It never owns or operates on the external resources.
/// Unselected entries stay in the result as `not_selected`, without a stop or
/// release directive. In-use or protected selections are blocked; unknown
/// eligibility remains unknown. Only permitted selections receive directives.
/// A nonempty, unique selection is required. The host must keep the registry
/// sealed and serialize owner effects until reconciliation.
class SelectedPurgeCoordinator final {
public:
    /// Validates the whole inventory, selected identities and owner receipts.
    /// Completion and byte totals cover the selected targets only. A missing,
    /// duplicated or unknown selection, a receipt for an unselected owner, or
    /// the same stale/invalid evidence rejected by full purge returns an error.
    /// This pure calculation retains no inputs and supports independent calls
    /// on immutable data from any thread; the caller manages data lifetimes.
    [[nodiscard]] OperationResult<CachePurgeResult> execute(const CachePurgeRequest&) const;
};
} // namespace ii::resource
