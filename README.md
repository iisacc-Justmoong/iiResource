# iiResource

iiResource defines independent C++23 value types and validation contracts for
logical resources, content revisions, storage locations, and replicas. IDs,
locators, content hashes, and observed verification are separate concepts.
The library uses iiSDKCore Contracts and has no GUI, storage, or network dependency;
a host supplies its own `ResourceSource`. A small C ABI provides the Python API.

Use `iisdk-builder build --mode library --project . --platform host` as the
standard build entry. The builder's `build/` tree can enable `BUILD_TESTING` and
`IIRESOURCE_BUILD_TESTS` for CTest; `install.sh` builds and tests before
installing. Public targets are `iiResource::iiResource` and `iiResource::C`.
See [the resource contract](docs/ResourceModel.md) for ownership, uncertainty,
and the Society adapter boundary.

External-resource location and revision observations, lifetime-scoped
invalidation events, and host-coordinated full or selected purge plans are
available through `#include <iiResource>`, the C ABI, and Python. The host
performs discovery, delivery, and deletion. See the [operation contract](docs/ExternalResources.md).
