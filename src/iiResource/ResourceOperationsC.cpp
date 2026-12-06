#include "ResourceOperationsC.h"
#include "ResourceOperations.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace r = ii::resource;
namespace {
// C strings are borrowed; converted C++ values live only for the native call.
std::string value(const char* input) { return input ? input : ""; }
template<class T> std::optional<T> optionalId(const char* input) {
    return input ? std::optional<T>{T{value(input)}} : std::nullopt;
}
bool flag(int input) noexcept { return input == 0 || input == 1; }
template<class Fn> int guard(Fn operation) noexcept {
    try { return static_cast<int>(operation()); }
    catch (...) { return static_cast<int>(r::Error::invalid_request); }
}
r::ResourceInvalidationEvent fromEvent(const iiresource_invalidation_event& event) {
    return {{value(event.resource_id)}, value(event.source_lifetime), event.sequence,
        static_cast<r::InvalidationReason>(event.reason), optionalId<r::RevisionId>(event.previous_revision),
        optionalId<r::RevisionId>(event.observed_revision), optionalId<r::ResourceId>(event.observed_resource_id),
        static_cast<r::Evidence>(event.evidence)};
}
// Presence flags prevent an absent observation from silently becoming zero.
r::Error fromVersion(const iiresource_version_evidence& input, r::ResourceVersionEvidence& output) {
    if (!flag(input.has_size) || !flag(input.has_modified_time)) return r::Error::invalid_request;
    if (input.digest_algorithm || input.digest_value)
        output.digest = r::Digest{value(input.digest_algorithm), value(input.digest_value), static_cast<r::Evidence>(input.digest_evidence)};
    else if (input.digest_evidence != IIRESOURCE_EVIDENCE_UNKNOWN) return r::Error::invalid_digest;
    if (input.has_size) output.size = r::ObservedSize{input.size_bytes, static_cast<r::Evidence>(input.size_evidence)};
    else if (input.size_evidence != IIRESOURCE_EVIDENCE_UNKNOWN) return r::Error::invalid_request;
    if (input.has_modified_time) output.modifiedTime = r::ObservedModifiedTime{input.modified_time_ns, value(input.time_basis),
        static_cast<r::Evidence>(input.modified_time_evidence)};
    else if (input.time_basis || input.modified_time_evidence != IIRESOURCE_EVIDENCE_UNKNOWN) return r::Error::invalid_request;
    return r::Error::none;
}
}

extern "C" int iiresource_locate_external(const iiresource_locator_request* request, iiresource_locator_result* result,
                                             size_t* indices, size_t capacity) {
    return guard([&] {
        if (!request || !result || !flag(request->search_complete) || capacity < request->observation_count ||
            (request->observation_count && (!request->observations || !indices))) return r::Error::invalid_request;
        r::ExternalResourceLocatorRequest input{{value(request->resource_id)}, request->search_complete != 0, {}};
        input.observations.reserve(request->observation_count);
        for (size_t i = 0; i < request->observation_count; ++i) {
            const auto& item = request->observations[i];
            input.observations.push_back({value(item.observation_id), {value(item.resource_id)},
                {optionalId<r::LocationId>(item.location_id), value(item.storage_id),
                 item.node_id ? std::optional<std::string>{value(item.node_id)} : std::nullopt,
                 value(item.locator), static_cast<r::Availability>(item.availability)},
                static_cast<r::Evidence>(item.identity_evidence)});
        }
        auto output = r::ExternalResourceLocator{}.execute(input);
        if (!output) return output.error();
        result->status = static_cast<int>(output->status);
        result->has_selection = output->selectedIndex.has_value();
        result->selected_index = output->selectedIndex.value_or(0);
        result->candidate_count = output->candidateIndices.size();
        if (!output->candidateIndices.empty()) std::copy(output->candidateIndices.begin(), output->candidateIndices.end(), indices);
        return r::Error::none;
    });
}

extern "C" int iiresource_validate_invalidation(const iiresource_invalidation_event* event) {
    return guard([&] { return event ? r::validate(fromEvent(*event)) : r::Error::invalid_request; });
}

extern "C" int iiresource_resolve_linked_revision(const iiresource_revision_request* request, iiresource_revision_result* result) {
    return guard([&] {
        if (!request || !result) return r::Error::invalid_request;
        r::LinkedResourceRevisionRequest input{{value(request->resource_id)}, optionalId<r::RevisionId>(request->linked_revision),
            optionalId<r::ResourceId>(request->observed_resource), optionalId<r::RevisionId>(request->observed_revision),
            static_cast<r::ExternalPresence>(request->presence), static_cast<r::Availability>(request->availability),
            static_cast<r::Evidence>(request->presence_evidence), static_cast<r::Evidence>(request->identity_evidence),
            static_cast<r::Evidence>(request->revision_evidence), value(request->source_lifetime), request->sequence};
        if (const auto error = fromVersion(request->linked_evidence, input.linkedEvidence); error != r::Error::none) return error;
        if (const auto error = fromVersion(request->observed_evidence, input.observedEvidence); error != r::Error::none) return error;
        auto output = r::LinkedResourceRevisionResolver{}.execute(input);
        if (!output) return output.error();
        result->relation = static_cast<int>(output->relation);
        result->evidence = static_cast<int>(output->evidence);
        result->has_event = output->event.has_value();
        result->digest_comparison = static_cast<int>(output->digestComparison);
        result->size_comparison = static_cast<int>(output->sizeComparison);
        result->modified_time_comparison = static_cast<int>(output->modifiedTimeComparison);
        result->event = {};
        if (output->event) {
            const auto& event = *output->event;
            // These pointers alias the original C request, never temporary C++ strings.
            result->event = {request->resource_id, request->source_lifetime, request->sequence, static_cast<int>(event.reason),
                request->linked_revision, event.observedRevision ? request->observed_revision : nullptr,
                event.observedResourceId ? request->observed_resource : nullptr, static_cast<int>(event.evidence)};
        }
        return r::Error::none;
    });
}

namespace {
// Marshal both public operations through one ownership and bounds check. The
// scope flag selects a pure coordinator; output strings borrow the C input.
int coordinate_purge(const iiresource_purge_request* request, iiresource_purge_decision* decisions,
                     size_t capacity, iiresource_purge_summary* summary, bool selected_only) {
    return guard([&] {
        if (!request || !summary || capacity < request->target_count ||
            (request->target_count && (!request->targets || !decisions)) ||
            (request->selected_count && !request->selected_target_ids) || (request->receipt_count && !request->receipts))
            return r::Error::invalid_request;
        if (!flag(request->registry_sealed) || !flag(request->registry_complete)) return r::Error::invalid_request;
        r::CachePurgeRequest input;
        input.requestId = value(request->request_id);
        input.registry = {value(request->application_id), value(request->registry_lifetime), request->registry_revision,
            request->registry_sealed != 0, request->registry_complete != 0};
        input.targets.reserve(request->target_count);
        input.selectedTargetIds.reserve(request->selected_count);
        input.receipts.reserve(request->receipt_count);
        for (size_t i = 0; i < request->target_count; ++i) {
            const auto& t = request->targets[i];
            if (!flag(t.has_estimated_bytes)) return r::Error::invalid_request;
            input.targets.push_back({value(t.target_id), value(t.owner_id), value(t.generation), value(t.category),
                optionalId<r::ResourceId>(t.resource_id), static_cast<r::PurgeEligibility>(t.eligibility),
                t.has_estimated_bytes ? std::optional<std::uint64_t>{t.estimated_bytes} : std::nullopt});
        }
        // The flat C target array is the host-attested registry inventory.
        input.registry.targets = input.targets;
        for (size_t i = 0; i < request->selected_count; ++i) input.selectedTargetIds.push_back(value(request->selected_target_ids[i]));
        for (size_t i = 0; i < request->receipt_count; ++i) {
            const auto& receipt = request->receipts[i];
            if (!flag(receipt.has_reclaimed_bytes) || !flag(receipt.quiesced) || !flag(receipt.has_remaining_units))
                return r::Error::invalid_request;
            input.receipts.push_back({value(receipt.request_id), value(receipt.target_id), value(receipt.owner_id), value(receipt.generation),
                static_cast<r::PurgeReceiptStatus>(receipt.status),
                receipt.has_reclaimed_bytes ? std::optional<std::uint64_t>{receipt.reclaimed_bytes} : std::nullopt, value(receipt.detail),
                value(receipt.application_id), value(receipt.registry_lifetime), receipt.registry_revision, receipt.quiesced != 0,
                receipt.has_remaining_units ? std::optional<std::uint64_t>{receipt.remaining_units} : std::nullopt,
                static_cast<r::Evidence>(receipt.release_evidence)});
        }
        auto output = selected_only ? r::SelectedPurgeCoordinator{}.execute(input)
                                    : r::CachePurgeCoordinator{}.execute(input);
        if (!output) return output.error();
        summary->reported_bytes = output->reportedBytes;
        summary->unmeasured_purges = output->unmeasuredPurges;
        summary->completion = static_cast<int>(output->completion);
        summary->all_returned = output->allReturned;
        // Keys and values borrow the caller's receipt buffers for this call only.
        std::unordered_map<std::string_view, const char*> details;
        for (size_t i = 0; i < request->receipt_count; ++i)
            if (request->receipts[i].target_id) details.emplace(request->receipts[i].target_id, request->receipts[i].detail);
        for (size_t i = 0; i < output->decisions.size(); ++i) {
            const auto& decision = output->decisions[i];
            const auto found = details.find(decision.targetId);
            const char* detail = found == details.end() ? nullptr : found->second;
            decisions[i] = {static_cast<int>(decision.outcome), decision.reclaimedBytes.has_value(), decision.reclaimedBytes.value_or(0), detail,
                decision.forceStopAndRelease, decision.requiresQuiescence, decision.remainingUnits.has_value(),
                decision.remainingUnits.value_or(0), static_cast<int>(decision.releaseEvidence)};
        }
        return r::Error::none;
    });
}
} // namespace

extern "C" int iiresource_coordinate_purge(const iiresource_purge_request* request, iiresource_purge_decision* decisions,
                                             size_t capacity, iiresource_purge_summary* summary) {
    return coordinate_purge(request, decisions, capacity, summary, false);
}

extern "C" int iiresource_coordinate_selected_purge(const iiresource_purge_request* request, iiresource_purge_decision* decisions,
                                                      size_t capacity, iiresource_purge_summary* summary) {
    return coordinate_purge(request, decisions, capacity, summary, true);
}
