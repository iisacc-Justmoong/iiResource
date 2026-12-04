#include <iiResource/Resource.h>
#include <cstdlib>
#include <iostream>
#include <type_traits>

using namespace ii::resource;
static void require(bool value,const char *message) {
    if (!value) { std::cerr << message << '\n'; std::exit(1); }
}
int main() {
    static_assert(!std::is_convertible_v<ResourceId,RevisionId>);
    static_assert(!std::is_convertible_v<LocationId,ReplicaId>);
    Resource file{{"asset-a"},"image.png","Work/image.png",RevisionId{"rev-a"}};
    ContentRevision revision{{"rev-a"},{"asset-a"},{},Digest{"sha256","same-bytes",Evidence::observed}};
    Location location{{},"store-a",{},"/work/image.png",Availability::unknown};
    Replica copy{{"replica-a"},{"asset-a"},{"rev-a"},{},"laptop:/cache/image.png",ReplicaState::unknown};
    Snapshot snapshot{file,revision,{location},{copy}};
    require(validate(snapshot)==Error::none,"valid snapshot rejected");
    require(copy.state==ReplicaState::unknown,"a locator is not proof of a replica");
    auto moved=snapshot; moved.resource.displayName="renamed.png"; moved.resource.displayPath="new/renamed.png";
    moved.locations[0].locator="/new/renamed.png";
    require(validate(moved)==Error::none && moved.resource.id==snapshot.resource.id
        && moved.revision->id==snapshot.revision->id,"rename changed identity or revision");
    auto sameBytes=revision; sameBytes.id={"rev-b"}; sameBytes.resourceId={"asset-b"};
    require(sameBytes.digest==revision.digest && sameBytes.resourceId!=revision.resourceId,
            "same bytes must not identify a logical resource");
    auto partial=snapshot; partial.revision.reset(); partial.locations.clear();
    require(validate(partial)==Error::none,"partial observations must remain representable");
    auto invalid=snapshot; invalid.revision->resourceId={"other"};
    require(validate(invalid)==Error::resource_mismatch,"wrong revision owner accepted");
    invalid=snapshot; invalid.replicas[0].resourceId={"other"};
    require(validate(invalid)==Error::resource_mismatch,"wrong replica owner accepted");
    invalid=snapshot; invalid.replicas[0].state=static_cast<ReplicaState>(99);
    require(validate(invalid)==Error::invalid_state,"unknown replica state accepted");
    invalid=snapshot; invalid.resource.observedRevision=RevisionId{"other"};
    require(validate(invalid)==Error::revision_mismatch,"wrong observed revision accepted");
    invalid=snapshot; invalid.revision->baseRevision=invalid.revision->id;
    require(validate(invalid)==Error::invalid_base_revision,"self-based revision accepted");
    invalid=snapshot; invalid.revision->digest=Digest{"sha256","",Evidence::unknown};
    require(validate(invalid)==Error::invalid_digest,"incomplete digest accepted");
    invalid=snapshot; invalid.replicas.push_back(copy);
    require(validate(invalid)==Error::duplicate_replica,"duplicate replica identity accepted");
    invalid=snapshot; invalid.locations={Location{LocationId{"loc"},"store",{},"a",Availability::unknown},
                                          Location{LocationId{"loc"},"store",{},"b",Availability::unknown}};
    require(validate(invalid)==Error::duplicate_location,"duplicate location identity accepted");
    invalid=snapshot; invalid.resource.id={""};
    require(validate(invalid)==Error::missing_resource_id,"empty resource identity accepted");
    return 0;
}
