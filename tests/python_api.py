from iiresource import Resource, ContentRevision, Location, Replica, Snapshot, ResourceError, Evidence, ReplicaState

resource = Resource("asset-a", "image.png", "work/image.png", "rev-a")
resource.validate()
ContentRevision("rev-a", "asset-a", digest_algorithm="sha256", digest_value="bytes", digest_evidence=Evidence.OBSERVED).validate()
Location(storage_id="store-a", locator="/work/image.png").validate()
Replica("replica-a", "asset-a", "rev-a", locator_hint="node-b:/image.png").validate()
assert Replica("replica-a", "asset-a", "rev-a").state == ReplicaState.UNKNOWN
try:
    Replica("replica-a", "asset-a", "rev-a", state=99).validate()
except ResourceError:
    pass
else:
    raise AssertionError("invalid replica state accepted")
try:
    ContentRevision("rev-a", "asset-a", digest_evidence=Evidence.VERIFIED).validate()
except ResourceError:
    pass
else:
    raise AssertionError("verification without a digest accepted")
Snapshot(resource, ContentRevision("rev-a", "asset-a"),
         [Location(storage_id="store-a", locator="/image.png")],
         [Replica("replica-a", "asset-a", "rev-a")]).validate()
try:
    Snapshot(resource, ContentRevision("rev-a", "different")).validate()
except ResourceError:
    pass
else:
    raise AssertionError("cross-resource revision accepted")

for value in (Resource(""), ContentRevision("", "asset-a"), Location(), Replica("r", "asset-a", "")):
    try:
        value.validate()
    except ResourceError:
        pass
    else:
        raise AssertionError(f"invalid value accepted: {value!r}")

try:
    Resource("bad\0id").validate()
except (ValueError, ResourceError):
    pass
else:
    raise AssertionError("embedded NUL accepted")
