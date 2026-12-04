from pathlib import Path
import sys
import iiresource

iiresource.Resource("installed-resource").validate()
native_path = Path(iiresource._library()._name).resolve()
assert native_path.is_relative_to(Path(sys.argv[1]).resolve())
library = iiresource.load_library(native_path)
located = iiresource.ExternalResourceLocator(library).execute(iiresource.ExternalResourceLocatorRequest("installed-resource"))
assert located.status == iiresource.LocateStatus.UNKNOWN
target = iiresource.CachePurgeTarget("clipboard", "host", "g1", "clipboard", eligibility=iiresource.PurgeEligibility.PERMITTED)
registry = iiresource.ResourceRegistrySnapshot("app", "scope", 1, True, True, [target])
plan = iiresource.CachePurgeCoordinator(library).execute(iiresource.CachePurgeRequest("job", [target], ["clipboard"], registry=registry))
assert plan.decisions[0].outcome == iiresource.PurgeOutcome.PENDING and plan.decisions[0].force_stop_and_release
