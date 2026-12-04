#include "ResourceC.h"
#include "Resource.h"
#include <optional>
#include <string>

namespace r=ii::resource;
namespace {
std::string value(const char *s) { return s ? s : ""; }
template<class T> std::optional<T> optionalId(const char *s) { return s ? std::optional<T>{T{value(s)}} : std::nullopt; }
template<class Fn> int guard(Fn fn) noexcept { try { return static_cast<int>(fn()); } catch (...) { return static_cast<int>(r::Error::invalid_text); } }
}
extern "C" int iiresource_validate_resource(const char *id,const char *name,const char *path,const char *revision) {
    return guard([&] { return r::validate(r::Resource{{value(id)},value(name),value(path),optionalId<r::RevisionId>(revision)}); });
}
extern "C" int iiresource_validate_revision(const char *id,const char *resource,const char *base,const char *algorithm,const char *digest,int evidence) {
    return guard([&] {
        std::optional<r::Digest> hash;
        if (!algorithm && !digest && evidence!=static_cast<int>(r::Evidence::unknown)) return r::Error::invalid_digest;
        if (algorithm || digest) hash=r::Digest{value(algorithm),value(digest),static_cast<r::Evidence>(evidence)};
        return r::validate(r::ContentRevision{{value(id)},{value(resource)},optionalId<r::RevisionId>(base),hash});
    });
}
extern "C" int iiresource_validate_location(const char *id,const char *storage,const char *node,const char *locator,int availability) {
    return guard([&] { return r::validate(r::Location{optionalId<r::LocationId>(id),value(storage),
        node ? std::optional<std::string>{value(node)} : std::nullopt,value(locator),static_cast<r::Availability>(availability)}); });
}
extern "C" int iiresource_validate_replica(const char *id,const char *resource,const char *revision,const char *location,const char *hint,int state) {
    return guard([&] { return r::validate(r::Replica{{value(id)},{value(resource)},{value(revision)},
        optionalId<r::LocationId>(location),value(hint),static_cast<r::ReplicaState>(state)}); });
}
extern "C" int iiresource_validate_links(const char *resource,const char *observed,const char *revision,const char *revisionResource,
    const char *const *locations,size_t locationCount,const char *const *replicas,const char *const *replicaResources,
    const char *const *replicaRevisions,size_t replicaCount) {
    return guard([&] {
        if ((locationCount && !locations) || (replicaCount && (!replicas || !replicaResources || !replicaRevisions))) return r::Error::invalid_text;
        r::Snapshot snapshot; snapshot.resource={{value(resource)},"","",optionalId<r::RevisionId>(observed)};
        if (revision) snapshot.revision=r::ContentRevision{{value(revision)},{value(revisionResource)},{},{}};
        for (size_t i=0;i<locationCount;++i) snapshot.locations.push_back({optionalId<r::LocationId>(locations[i]),"",{},"",r::Availability::unknown});
        for (size_t i=0;i<replicaCount;++i) snapshot.replicas.push_back({{value(replicas[i])},{value(replicaResources[i])},
            {value(replicaRevisions[i])},{},"",r::ReplicaState::unknown});
        return r::validate(snapshot);
    });
}
extern "C" const char *iiresource_error_message(int error) { return r::errorMessage(static_cast<r::Error>(error)); }
