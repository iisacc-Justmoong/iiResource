#include <iiResource/ResourceOperations.h>
#include <iostream>
#include <stdexcept>
using namespace ii::resource;
namespace {
void check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
}
int main() try {
    CachePurgeTarget history{"history", "document", "h1", "history", {}, PurgeEligibility::permitted, 64};
    CachePurgeTarget clipboard{"clipboard", "shell", "c1", "clipboard", {}, PurgeEligibility::in_use, 128};
    CachePurgeTarget compute{"compute", "renderer", "g1", "gpu", {}, PurgeEligibility::protected_target, {}};
    ResourceRegistrySnapshot registry{"app", "lifetime", 5, true, true, {history, clipboard, compute}};
    CachePurgeRequest request{"job", {}, {"history"}, {}, registry};
    auto plan = SelectedPurgeCoordinator{}.execute(request);
    check(plan && plan->decisions.size() == 3 && !plan->allReturned && plan->completion == PurgeCompletion::in_progress,
          "selected plan did not include a pending history");
    check(plan->decisions[0].outcome == PurgeOutcome::pending && plan->decisions[0].forceStopAndRelease &&
          plan->decisions[0].requiresQuiescence, "history was not selected for release");
    for (int i : {1, 2}) check(plan->decisions[i].outcome == PurgeOutcome::not_selected &&
        !plan->decisions[i].forceStopAndRelease && !plan->decisions[i].requiresQuiescence,
        "unselected clipboard or renderer was included");
    auto forced = CachePurgeCoordinator{}.execute(request);
    check(forced && forced->decisions[1].forceStopAndRelease && forced->decisions[2].forceStopAndRelease,
          "existing full purge contract changed");
    auto blocked_request = request;
    blocked_request.selectedTargetIds = {"clipboard", "compute"};
    const auto blocked = SelectedPurgeCoordinator{}.execute(blocked_request);
    check(blocked && blocked->decisions[1].outcome == PurgeOutcome::blocked &&
          blocked->decisions[2].outcome == PurgeOutcome::blocked &&
          !blocked->decisions[1].forceStopAndRelease && !blocked->decisions[2].forceStopAndRelease &&
          !blocked->allReturned, "selected purge forced an in-use or protected target");
    blocked_request.registry.targets[1].eligibility = PurgeEligibility::unknown;
    const auto unknown = SelectedPurgeCoordinator{}.execute(blocked_request);
    check(unknown && unknown->decisions[1].outcome == PurgeOutcome::unknown &&
          !unknown->decisions[1].forceStopAndRelease && !unknown->allReturned,
          "unknown selected authority was treated as permission");
    blocked_request.receipts = {{"job", "clipboard", "shell", "c1", PurgeReceiptStatus::purged, {}, "", 
                                "app", "lifetime", 5, true, 0, Evidence::verified}};
    check(!SelectedPurgeCoordinator{}.execute(blocked_request), "an unknown owner supplied a successful release receipt");
    CachePurgeReceipt receipt{"job", "history", "document", "h1", PurgeReceiptStatus::purged, 64, "", 
        "app", "lifetime", 5, true, 0, Evidence::verified};
    request.receipts = {receipt};
    auto done = SelectedPurgeCoordinator{}.execute(request);
    check(done && done->completion == PurgeCompletion::complete && done->allReturned && done->reportedBytes == 64 &&
          done->decisions[0].outcome == PurgeOutcome::purged &&
          done->decisions[1].outcome == PurgeOutcome::not_selected, "verified selected cleanup did not complete alone");
    request.receipts[0].generation = "stale";
    check(!SelectedPurgeCoordinator{}.execute(request), "stale selected receipt was accepted");
    request.receipts = {receipt}; request.receipts[0].releaseEvidence = Evidence::unknown;
    auto missing = SelectedPurgeCoordinator{}.execute(request);
    check(missing && !missing->allReturned && missing->decisions[0].outcome == PurgeOutcome::unverified,
          "unverified selected release was accepted as complete");
    request.receipts = {receipt}; request.receipts[0].targetId = "clipboard";
    request.receipts[0].ownerId = "shell"; request.receipts[0].generation = "c1";
    check(!SelectedPurgeCoordinator{}.execute(request), "unselected receipt was accepted");
    request.receipts.clear(); request.selectedTargetIds.clear();
    check(!SelectedPurgeCoordinator{}.execute(request), "empty selection was accepted");
    request.selectedTargetIds = {"history", "history"};
    check(!SelectedPurgeCoordinator{}.execute(request), "duplicate target selection was accepted");
    request.selectedTargetIds = {"missing"};
    check(!SelectedPurgeCoordinator{}.execute(request), "unknown selection was accepted");
    request.selectedTargetIds = {"history"}; request.registry.sealed = false;
    check(!SelectedPurgeCoordinator{}.execute(request), "unsealed registry was accepted");
    request.registry.sealed = true; request.registry.complete = false;
    check(!SelectedPurgeCoordinator{}.execute(request), "incomplete registry was accepted");
    std::cout << "SELECTED_PURGE_OK\n";
    return 0;
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
