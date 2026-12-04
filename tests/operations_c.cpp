#include <iiResource>

#include <cstdlib>
#include <cstring>
#include <iostream>

namespace {
void require(bool condition, const char* message) {
    if (!condition) { std::cerr << message << '\n'; std::exit(1); }
}
}

int main() {
    iiresource_locator_request locate{"asset", 1, nullptr, 0};
    iiresource_locator_result located{};
    require(iiresource_locate_external(&locate, &located, nullptr, 0) == 0 && located.status == IIRESOURCE_LOCATE_NOT_FOUND,
            "empty C search failed");
    require(iiresource_locate_external(nullptr, &located, nullptr, 0) != 0, "null C request was accepted");

    iiresource_revision_request revision{"asset", "old", "asset", "new", IIRESOURCE_PRESENCE_PRESENT,
        IIRESOURCE_AVAILABILITY_AVAILABLE, IIRESOURCE_EVIDENCE_OBSERVED, IIRESOURCE_EVIDENCE_VERIFIED,
        IIRESOURCE_EVIDENCE_VERIFIED, "scope", 2};
    iiresource_revision_result resolved{};
    require(iiresource_resolve_linked_revision(&revision, &resolved) == 0 && resolved.relation == IIRESOURCE_REVISION_CHANGED &&
            resolved.has_event && resolved.event.evidence == IIRESOURCE_EVIDENCE_OBSERVED &&
            iiresource_validate_invalidation(&resolved.event) == 0 && std::strcmp(resolved.event.observed_revision, "new") == 0,
            "C revision or borrowed event data failed");
    revision.linked_revision = nullptr; revision.observed_revision = nullptr; revision.revision_evidence = IIRESOURCE_EVIDENCE_UNKNOWN;
    revision.linked_evidence.digest_algorithm = "sha256"; revision.linked_evidence.digest_value = "a";
    revision.linked_evidence.digest_evidence = IIRESOURCE_EVIDENCE_VERIFIED;
    revision.observed_evidence.digest_algorithm = "sha256"; revision.observed_evidence.digest_value = "b";
    revision.observed_evidence.digest_evidence = IIRESOURCE_EVIDENCE_VERIFIED;
    revision.linked_evidence.has_modified_time = revision.observed_evidence.has_modified_time = 1;
    revision.linked_evidence.modified_time_ns = -1; revision.observed_evidence.modified_time_ns = 3;
    revision.linked_evidence.time_basis = revision.observed_evidence.time_basis = "unix-ns";
    revision.linked_evidence.modified_time_evidence = revision.observed_evidence.modified_time_evidence = IIRESOURCE_EVIDENCE_OBSERVED;
    require(iiresource_resolve_linked_revision(&revision, &resolved) == 0 && resolved.relation == IIRESOURCE_CONTENT_CHANGED &&
            resolved.digest_comparison == IIRESOURCE_COMPARE_DIFFERENT && resolved.modified_time_comparison == IIRESOURCE_COMPARE_DIFFERENT &&
            resolved.event.reason == IIRESOURCE_INVALIDATE_CONTENT && resolved.event.observed_revision == nullptr,
            "C evidence comparison invented a revision or lost changes");

    iiresource_purge_target targets[] = {{"undo", "editor", "gen", "history", nullptr, IIRESOURCE_PURGE_PERMITTED, 1, 100},
                                         {"clip", "shell", "v2", "clipboard", nullptr, IIRESOURCE_PURGE_PERMITTED, 0, 0}};
    const char* selected[] = {"old-selection", "old-selection"};
    iiresource_purge_receipt receipts[] = {{"job", "undo", "editor", "gen", IIRESOURCE_RECEIPT_FAILED, 0, 0, "owner refused",
        "app", "scope", 3, 0, 0, 0, IIRESOURCE_EVIDENCE_UNKNOWN}};
    iiresource_purge_request request{"job", targets, 2, selected, 2, receipts, 1, "app", "scope", 3, 1, 1};
    iiresource_purge_decision decisions[2]{};
    iiresource_purge_summary summary{};
    require(iiresource_coordinate_purge(&request, decisions, 2, &summary) == 0 && decisions[0].outcome == IIRESOURCE_PURGE_FAILED &&
            decisions[1].outcome == IIRESOURCE_PURGE_PENDING && decisions[1].force_stop_and_release &&
            summary.reported_bytes == 0 && summary.completion == IIRESOURCE_PURGE_COMPLETION_FAILED && !summary.all_returned &&
            std::strcmp(decisions[0].detail, "owner refused") == 0 && std::strcmp(targets[0].generation, "gen") == 0,
            "C purge failed to preserve partial failure or input buffers");
    require(iiresource_coordinate_purge(&request, decisions, 1, &summary) != 0, "undersized C output buffer accepted");
    request.registry_complete = 0;
    require(iiresource_coordinate_purge(&request, decisions, 2, &summary) != 0, "C API accepted incomplete registry");
    request.registry_complete = 1;
    receipts[0].generation = "stale";
    require(iiresource_coordinate_purge(&request, decisions, 2, &summary) != 0, "C API accepted stale generation");
    iiresource_purge_receipt verified[] = {
        {"job", "undo", "editor", "gen", IIRESOURCE_RECEIPT_PURGED, 1, 100, "", "app", "scope", 3, 1, 1, 0, IIRESOURCE_EVIDENCE_VERIFIED},
        {"job", "clip", "shell", "v2", IIRESOURCE_RECEIPT_ALREADY_ABSENT, 0, 0, "", "app", "scope", 3, 1, 1, 0, IIRESOURCE_EVIDENCE_VERIFIED}};
    request.receipts = verified; request.receipt_count = 2; request.selected_count = 1;
    require(iiresource_coordinate_purge(&request, decisions, 2, &summary) == 0 && summary.all_returned &&
            summary.completion == IIRESOURCE_PURGE_COMPLETION_COMPLETE && decisions[1].outcome == IIRESOURCE_PURGE_ALREADY_ABSENT &&
            decisions[1].requires_quiescence && !decisions[1].force_stop_and_release,
            "C API did not reconcile the full verified inventory");
    verified[1].has_remaining_units = 0;
    require(iiresource_coordinate_purge(&request, decisions, 2, &summary) == 0 && !summary.all_returned &&
            decisions[1].outcome == IIRESOURCE_PURGE_UNVERIFIED, "C API accepted a missing remaining-resource proof");
    return 0;
}
