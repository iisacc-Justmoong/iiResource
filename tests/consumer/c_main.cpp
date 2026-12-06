#include <iiResource>

int main() {
    iiresource_locator_request input{"installed", 0, nullptr, 0};
    iiresource_locator_result output{};
    iiresource_purge_target targets[] = {{"history", "document", "h1", "history", nullptr, IIRESOURCE_PURGE_PERMITTED, 0, 0},
                                         {"clipboard", "shell", "c1", "clipboard", nullptr, IIRESOURCE_PURGE_PERMITTED, 0, 0}};
    const char* selected[] = {"history"};
    iiresource_purge_request request{"job", targets, 2, selected, 1, nullptr, 0, "app", "life", 1, 1, 1};
    iiresource_purge_decision decisions[2]{}; iiresource_purge_summary summary{};
    return iiresource_locate_external(&input, &output, nullptr, 0) == 0 && output.status == IIRESOURCE_LOCATE_UNKNOWN &&
        iiresource_coordinate_selected_purge(&request, decisions, 2, &summary) == 0 &&
        decisions[0].outcome == IIRESOURCE_PURGE_PENDING && decisions[1].outcome == IIRESOURCE_PURGE_NOT_SELECTED ? 0 : 1;
}
