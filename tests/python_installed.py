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
other = iiresource.CachePurgeTarget("history", "document", "g2", "history", eligibility=iiresource.PurgeEligibility.PERMITTED)
registry = iiresource.ResourceRegistrySnapshot("app", "scope", 1, True, True, [target, other])
selected = iiresource.SelectedPurgeCoordinator(library).execute(iiresource.CachePurgeRequest("job", selected_target_ids=["history"], registry=registry))
assert selected.decisions[0].outcome == iiresource.PurgeOutcome.NOT_SELECTED and not selected.decisions[0].force_stop_and_release
assert selected.decisions[1].outcome == iiresource.PurgeOutcome.PENDING and selected.decisions[1].force_stop_and_release
