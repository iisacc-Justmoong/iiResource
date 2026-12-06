import os
from iiresource import (CachePurgeTarget, CachePurgeRequest, CachePurgeReceipt, Evidence,
    PurgeEligibility, PurgeOutcome, PurgeReceiptStatus, PurgeCompletion, ResourceRegistrySnapshot,
    SelectedPurgeCoordinator, ResourceError, load_library)

library = load_library(os.environ["IIRESOURCE_LIBRARY"])
targets = [CachePurgeTarget("history", "document", "h1", "history", eligibility=PurgeEligibility.PERMITTED),
           CachePurgeTarget("clipboard", "shell", "c1", "clipboard", eligibility=PurgeEligibility.IN_USE)]
registry = ResourceRegistrySnapshot("app", "life", 4, True, True, targets)
request = CachePurgeRequest("job", selected_target_ids=["history"], registry=registry)
coordinator = SelectedPurgeCoordinator(library)
plan = coordinator.execute(request)
assert plan.decisions[0].outcome == PurgeOutcome.PENDING and plan.decisions[0].force_stop_and_release
assert plan.decisions[1].outcome == PurgeOutcome.NOT_SELECTED and not plan.decisions[1].force_stop_and_release
receipt = CachePurgeReceipt("job", "history", "document", "h1", PurgeReceiptStatus.PURGED,
    application_id="app", registry_lifetime="life", registry_revision=4, quiesced=True,
    remaining_units=0, release_evidence=Evidence.VERIFIED)
completed = coordinator.execute(CachePurgeRequest("job", selected_target_ids=["history"], receipts=[receipt], registry=registry))
assert completed.all_returned and completed.completion == PurgeCompletion.COMPLETE
assert completed.decisions[1].outcome == PurgeOutcome.NOT_SELECTED
try:
    coordinator.execute(CachePurgeRequest("job", selected_target_ids=[], registry=registry))
except ResourceError:
    pass
else:
    raise AssertionError("empty selection was accepted")
print("SELECTED_PURGE_PYTHON_OK")
