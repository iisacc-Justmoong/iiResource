#include "Resource.h"
#include <unordered_set>

namespace ii::resource {
namespace {
bool invalid(const std::string &value) noexcept { return value.find('\0')!=std::string::npos; }
template<class T> bool missing(const Id<T> &id) noexcept { return id.value.empty(); }
template<class T> bool bad(const Id<T> &id) noexcept { return invalid(id.value); }
template<class T> bool bad(const std::optional<Id<T>> &id) noexcept { return id && (missing(*id)||bad(*id)); }
bool valid(Evidence value) noexcept {
    switch(value) { case Evidence::unknown:case Evidence::observed:case Evidence::verified:case Evidence::failed:return true; } return false;
}
bool valid(Availability value) noexcept {
    switch(value) { case Availability::unknown:case Availability::available:case Availability::disconnected:case Availability::permission_denied:case Availability::error:return true; } return false;
}
bool valid(ReplicaState value) noexcept {
    switch(value) { case ReplicaState::unknown:case ReplicaState::reported_present:case ReplicaState::verified_present:case ReplicaState::unavailable:return true; } return false;
}
}
Error validate(const Resource &value) noexcept {
    if (missing(value.id)) return Error::missing_resource_id;
    if (bad(value.id) || bad(value.observedRevision) || invalid(value.displayName) || invalid(value.displayPath)) return Error::invalid_text;
    return Error::none;
}
Error validate(const ContentRevision &value) noexcept {
    if (missing(value.id)) return Error::missing_revision_id;
    if (missing(value.resourceId)) return Error::missing_resource_id;
    if (bad(value.id) || bad(value.resourceId) || bad(value.baseRevision)) return Error::invalid_text;
    if (value.baseRevision && *value.baseRevision==value.id) return Error::invalid_base_revision;
    if (value.digest && (value.digest->algorithm.empty() || value.digest->value.empty() ||
        invalid(value.digest->algorithm) || invalid(value.digest->value))) return Error::invalid_digest;
    if (value.digest && !valid(value.digest->evidence)) return Error::invalid_state;
    return Error::none;
}
Error validate(const Location &value) noexcept {
    if (!value.id && value.storageId.empty() && value.locator.empty()) return Error::invalid_location;
    if (bad(value.id) || invalid(value.storageId) || invalid(value.locator) || (value.nodeId && (value.nodeId->empty() || invalid(*value.nodeId)))) return Error::invalid_text;
    if (!valid(value.availability)) return Error::invalid_state;
    return Error::none;
}
Error validate(const Replica &value) noexcept {
    if (missing(value.id)) return Error::missing_replica_id;
    if (missing(value.resourceId)) return Error::missing_resource_id;
    if (missing(value.revisionId)) return Error::missing_revision_id;
    if (bad(value.id) || bad(value.resourceId) || bad(value.revisionId) || bad(value.locationId) || invalid(value.locatorHint)) return Error::invalid_text;
    if (!valid(value.state)) return Error::invalid_state;
    return Error::none;
}
Error validate(const Snapshot &value) {
    if (const auto error=validate(value.resource);error!=Error::none) return error;
    if (value.revision) {
        if (const auto error=validate(*value.revision);error!=Error::none) return error;
        if (value.revision->resourceId!=value.resource.id) return Error::resource_mismatch;
        if (value.resource.observedRevision && value.revision->id!=*value.resource.observedRevision) return Error::revision_mismatch;
    }
    std::unordered_set<std::string> locations,replicas;
    for (const auto &location:value.locations) {
        if (const auto error=validate(location);error!=Error::none) return error;
        if (location.id && !locations.insert(location.id->value).second) return Error::duplicate_location;
    }
    for (const auto &replica:value.replicas) {
        if (const auto error=validate(replica);error!=Error::none) return error;
        if (replica.resourceId!=value.resource.id) return Error::resource_mismatch;
        if (!replicas.insert(replica.id.value).second) return Error::duplicate_replica;
    }
    return Error::none;
}
const char *errorMessage(Error value) noexcept {
    switch(value) {
    case Error::none:return "No error";
    case Error::missing_resource_id:return "Resource ID is required";
    case Error::missing_revision_id:return "Revision ID is required";
    case Error::missing_replica_id:return "Replica ID is required";
    case Error::invalid_location:return "Location needs an ID, storage, or locator";
    case Error::invalid_base_revision:return "A revision cannot be its own base";
    case Error::invalid_digest:return "Digest requires an algorithm and value";
    case Error::resource_mismatch:return "Objects refer to different resources";
    case Error::revision_mismatch:return "Observed revision does not match";
    case Error::duplicate_location:return "Duplicate location ID";
    case Error::duplicate_replica:return "Duplicate replica ID";
    case Error::invalid_text:return "A value is invalid";
    case Error::invalid_state:return "An observation state is invalid";
    case Error::invalid_request:return "Request or event is invalid";
    case Error::duplicate_observation:return "Duplicate observation ID";
    case Error::duplicate_target:return "Duplicate purge target ID";
    case Error::duplicate_selection:return "Duplicate purge selection";
    case Error::invalid_receipt:return "Purge receipt is invalid or unauthorized";
    case Error::stale_generation:return "Purge receipt refers to a stale target generation";
    case Error::size_overflow:return "Reported byte count overflowed";
    case Error::registry_unsealed:return "Resource registry is not sealed";
    case Error::registry_incomplete:return "Registered resource inventory is incomplete";
    case Error::registry_mismatch:return "Receipt does not match the registered resource snapshot";
    }
    return "Unknown error";
}
}
