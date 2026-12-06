#include <iiResource/ResourceOperationsC.h>
#include <iostream>
#include <stdexcept>
namespace { void check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); } }
int main() try {
    iiresource_purge_target targets[] = {{"history", "document", "h1", "history", nullptr, IIRESOURCE_PURGE_PERMITTED, 1, 64},
                                        {"clipboard", "shell", "c1", "clipboard", nullptr, IIRESOURCE_PURGE_IN_USE, 0, 0}};
    const char* selected[] = {"history"};
    iiresource_purge_request request{"job", targets, 2, selected, 1, nullptr, 0, "app", "life", 4, 1, 1};
    iiresource_purge_decision decisions[2]{}; iiresource_purge_summary summary{};
    check(iiresource_coordinate_selected_purge(&request, decisions, 2, &summary) == 0 &&
          decisions[0].outcome == IIRESOURCE_PURGE_PENDING && decisions[0].force_stop_and_release &&
          decisions[1].outcome == IIRESOURCE_PURGE_NOT_SELECTED && !decisions[1].force_stop_and_release,
          "C selected purge included another owner");
    iiresource_purge_receipt receipt{"job", "history", "document", "h1", IIRESOURCE_RECEIPT_PURGED, 1, 64, "", 
        "app", "life", 4, 1, 1, 0, IIRESOURCE_EVIDENCE_VERIFIED};
    request.receipts = &receipt; request.receipt_count = 1;
    check(iiresource_coordinate_selected_purge(&request, decisions, 2, &summary) == 0 && summary.all_returned &&
          decisions[1].outcome == IIRESOURCE_PURGE_NOT_SELECTED, "C selected receipt did not complete");
    request.selected_count = 0;
    check(iiresource_coordinate_selected_purge(&request, decisions, 2, &summary) != 0, "C empty selection was accepted");
    std::cout << "SELECTED_PURGE_C_OK\n"; return 0;
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
