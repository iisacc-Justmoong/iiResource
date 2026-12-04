#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ii::resource {
template<class Tag> struct Id final {
    std::string value;
    bool operator==(const Id &) const = default;
};
struct ResourceTag; struct RevisionTag; struct LocationTag; struct ReplicaTag;
using ResourceId=Id<ResourceTag>;
using RevisionId=Id<RevisionTag>;
using LocationId=Id<LocationTag>;
using ReplicaId=Id<ReplicaTag>;

enum class Evidence { unknown, observed, verified, failed };
enum class Availability { unknown, available, disconnected, permission_denied, error };
enum class ReplicaState { unknown, reported_present, verified_present, unavailable };

struct Digest final {
    std::string algorithm, value;
    Evidence evidence=Evidence::unknown;
    bool operator==(const Digest &) const = default;
};
struct Resource final {
    ResourceId id;
    std::string displayName, displayPath;
    // An observation is not an authoritative or remotely committed head.
    std::optional<RevisionId> observedRevision;
    bool operator==(const Resource &) const = default;
};
struct ContentRevision final {
    RevisionId id;
    ResourceId resourceId;
    std::optional<RevisionId> baseRevision;
    std::optional<Digest> digest;
    bool operator==(const ContentRevision &) const = default;
};
struct Location final {
    // The locator or storage identifier is not substituted for an unknown ID.
    std::optional<LocationId> id;
    std::string storageId;
    std::optional<std::string> nodeId;
    std::string locator;
    Availability availability=Availability::unknown;
    bool operator==(const Location &) const = default;
};
struct Replica final {
    ReplicaId id;
    ResourceId resourceId;
    RevisionId revisionId;
    std::optional<LocationId> locationId;
    std::string locatorHint;
    // A stored declaration never proves the target is present or verified.
    ReplicaState state=ReplicaState::unknown;
    bool operator==(const Replica &) const = default;
};
struct Snapshot final {
    Resource resource;
    std::optional<ContentRevision> revision;
    std::vector<Location> locations;
    std::vector<Replica> replicas;
    bool operator==(const Snapshot &) const = default;
};

enum class Error {
    none, missing_resource_id, missing_revision_id, missing_replica_id,
    invalid_location, invalid_base_revision, invalid_digest, resource_mismatch,
    revision_mismatch, duplicate_location, duplicate_replica, invalid_text, invalid_state,
    invalid_request, duplicate_observation, duplicate_target, duplicate_selection,
    invalid_receipt, stale_generation, size_overflow, registry_unsealed,
    registry_incomplete, registry_mismatch
};
[[nodiscard]] Error validate(const Resource &) noexcept;
[[nodiscard]] Error validate(const ContentRevision &) noexcept;
[[nodiscard]] Error validate(const Location &) noexcept;
[[nodiscard]] Error validate(const Replica &) noexcept;
[[nodiscard]] Error validate(const Snapshot &);
[[nodiscard]] const char *errorMessage(Error) noexcept;

// The owner supplies storage and lifetime-scoped notifications. This interface
// has no dependency on a filesystem, container, framework or app.
enum class QueryStatus { found, not_found, unavailable, unsupported };
struct QueryResult { QueryStatus status=QueryStatus::unsupported; std::optional<Snapshot> snapshot; std::string detail; };
struct Change { ResourceId resourceId; std::optional<RevisionId> revisionId; };
class Subscription { public: virtual ~Subscription()=default; };
class ResourceSource {
public:
    using Observer=std::function<void(const Change &)>;
    virtual ~ResourceSource()=default;
    [[nodiscard]] virtual QueryResult read(const ResourceId &) const=0;
    [[nodiscard]] virtual std::unique_ptr<Subscription> subscribe(const ResourceId &,Observer)=0;
};
}
