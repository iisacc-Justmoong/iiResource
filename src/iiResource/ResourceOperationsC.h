#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* These integer values match the C++ evidence and availability enums. */
enum { IIRESOURCE_EVIDENCE_UNKNOWN, IIRESOURCE_EVIDENCE_OBSERVED, IIRESOURCE_EVIDENCE_VERIFIED, IIRESOURCE_EVIDENCE_FAILED };
enum { IIRESOURCE_AVAILABILITY_UNKNOWN, IIRESOURCE_AVAILABILITY_AVAILABLE, IIRESOURCE_AVAILABILITY_DISCONNECTED,
       IIRESOURCE_AVAILABILITY_PERMISSION_DENIED, IIRESOURCE_AVAILABILITY_ERROR };
enum { IIRESOURCE_LOCATE_UNKNOWN, IIRESOURCE_LOCATE_VERIFIED, IIRESOURCE_LOCATE_OBSERVED, IIRESOURCE_LOCATE_AMBIGUOUS,
       IIRESOURCE_LOCATE_UNAVAILABLE, IIRESOURCE_LOCATE_NOT_FOUND };
enum { IIRESOURCE_PRESENCE_UNKNOWN, IIRESOURCE_PRESENCE_PRESENT, IIRESOURCE_PRESENCE_MISSING };
enum { IIRESOURCE_REVISION_UNKNOWN, IIRESOURCE_REVISION_UNCHANGED, IIRESOURCE_REVISION_CHANGED, IIRESOURCE_REVISION_MISSING,
       IIRESOURCE_REVISION_UNAVAILABLE, IIRESOURCE_REVISION_DIFFERENT_RESOURCE, IIRESOURCE_CONTENT_CHANGED,
       IIRESOURCE_METADATA_CHANGED, IIRESOURCE_DIGEST_MATCHES, IIRESOURCE_METADATA_MATCHES, IIRESOURCE_EVIDENCE_CONFLICT };
enum { IIRESOURCE_COMPARE_UNKNOWN, IIRESOURCE_COMPARE_MATCHES, IIRESOURCE_COMPARE_DIFFERENT, IIRESOURCE_COMPARE_INCOMPARABLE };
enum { IIRESOURCE_INVALIDATE_REVISION, IIRESOURCE_INVALIDATE_MISSING, IIRESOURCE_INVALIDATE_IDENTITY,
       IIRESOURCE_INVALIDATE_CONTENT, IIRESOURCE_INVALIDATE_METADATA, IIRESOURCE_INVALIDATE_CONFLICT };
enum { IIRESOURCE_PURGE_UNKNOWN, IIRESOURCE_PURGE_PERMITTED, IIRESOURCE_PURGE_IN_USE, IIRESOURCE_PURGE_PROTECTED };
enum { IIRESOURCE_RECEIPT_PURGED, IIRESOURCE_RECEIPT_ALREADY_ABSENT, IIRESOURCE_RECEIPT_FAILED };
enum { IIRESOURCE_PURGE_NOT_SELECTED, IIRESOURCE_PURGE_PENDING, IIRESOURCE_PURGE_BLOCKED, IIRESOURCE_PURGE_OUTCOME_UNKNOWN,
       IIRESOURCE_PURGE_DONE, IIRESOURCE_PURGE_ALREADY_ABSENT, IIRESOURCE_PURGE_FAILED, IIRESOURCE_PURGE_UNVERIFIED };
enum { IIRESOURCE_PURGE_COMPLETION_IN_PROGRESS, IIRESOURCE_PURGE_COMPLETION_COMPLETE, IIRESOURCE_PURGE_COMPLETION_FAILED };

/* All strings and arrays are borrowed for the call. The caller keeps inputs
   immutable during execution and provides output buffers disjoint from them.
   IDs are caller assigned; NULL location_id/node_id mean genuinely unknown. */
typedef struct {
    const char *observation_id, *resource_id, *location_id, *storage_id, *node_id, *locator;
    int availability, identity_evidence;
} iiresource_external_observation;
typedef struct {
    const char *resource_id;
    int search_complete;
    const iiresource_external_observation *observations;
    size_t observation_count;
} iiresource_locator_request;
typedef struct {
    int status, has_selection;
    size_t selected_index, candidate_count;
} iiresource_locator_result;
/* candidate_indices has room for observation_count entries; its contents and
   result are defined only on success. A zero count permits NULL pointers. */
int iiresource_locate_external(const iiresource_locator_request *request, iiresource_locator_result *result,
                               size_t *candidate_indices, size_t capacity);

/* Event string pointers returned by the resolver alias the request strings;
   the caller must keep those strings alive while reading the event. */
typedef struct {
    const char *resource_id, *source_lifetime;
    uint64_t sequence;
    int reason;
    const char *previous_revision, *observed_revision, *observed_resource_id;
    int evidence;
} iiresource_invalidation_event;
int iiresource_validate_invalidation(const iiresource_invalidation_event *event);
/* Optional digest, size and timestamp evidence supplied by the caller. A
   timestamp basis names the clock and precision; only identical bases compare. */
typedef struct {
    const char *digest_algorithm, *digest_value;
    int digest_evidence;
    int has_size;
    uint64_t size_bytes;
    int size_evidence;
    int has_modified_time;
    int64_t modified_time_ns;
    const char *time_basis;
    int modified_time_evidence;
} iiresource_version_evidence;
typedef struct {
    const char *resource_id, *linked_revision, *observed_resource, *observed_revision;
    int presence, availability, presence_evidence, identity_evidence, revision_evidence;
    const char *source_lifetime;
    uint64_t sequence;
    iiresource_version_evidence linked_evidence, observed_evidence;
} iiresource_revision_request;
typedef struct {
    int relation, evidence, has_event;
    iiresource_invalidation_event event;
    int digest_comparison, size_comparison, modified_time_comparison;
} iiresource_revision_result;
int iiresource_resolve_linked_revision(const iiresource_revision_request *request, iiresource_revision_result *result);

/* Targets and receipts identify independent owner, target, and generation.
   The actual purge is always performed by the host/owner, never by iiResource. */
typedef struct {
    const char *target_id, *owner_id, *generation, *category, *resource_id;
    int eligibility, has_estimated_bytes;
    uint64_t estimated_bytes;
} iiresource_purge_target;
typedef struct {
    const char *request_id, *target_id, *owner_id, *generation;
    int status, has_reclaimed_bytes;
    uint64_t reclaimed_bytes;
    const char *detail;
    const char *application_id, *registry_lifetime;
    uint64_t registry_revision;
    int quiesced, has_remaining_units;
    uint64_t remaining_units;
    int release_evidence;
} iiresource_purge_receipt;
typedef struct {
    const char *request_id;
    const iiresource_purge_target *targets;
    size_t target_count;
    const char *const *selected_target_ids;
    size_t selected_count;
    const iiresource_purge_receipt *receipts;
    size_t receipt_count;
    const char *application_id, *registry_lifetime;
    uint64_t registry_revision;
    /* Host attestation: registrations are closed and targets is the complete
       inventory for this registry revision until the operation completes. */
    int registry_sealed, registry_complete;
} iiresource_purge_request;
typedef struct {
    int outcome, has_reclaimed_bytes;
    uint64_t reclaimed_bytes;
    /* Aliases a supplied receipt's detail; NULL means no detail. */
    const char *detail;
    int force_stop_and_release, requires_quiescence, has_remaining_units;
    uint64_t remaining_units;
    int release_evidence;
} iiresource_purge_decision;
typedef struct {
    uint64_t reported_bytes;
    size_t unmeasured_purges;
    int completion, all_returned;
} iiresource_purge_summary;
/* decisions has target_count slots and follows the complete registry target
   array. Selection hints are ignored; the host must execute all directives. A
   verified completed target no longer has an outstanding force directive.
   Success requires owner-attested quiescence, zero remaining units and verified
   release. Results are defined only after a zero return code. */
int iiresource_coordinate_purge(const iiresource_purge_request *request, iiresource_purge_decision *decisions,
                                size_t capacity, iiresource_purge_summary *summary);

/* As above, but requires a nonempty, unique selection of registered target
   IDs. Unselected entries return NOT_SELECTED with no release directive;
   in-use/protected or unknown targets are blocked or remain unknown.
   Results and byte totals cover selected targets; unselected receipts fail.
   Buffers and borrowed detail strings have the same lifetime contract as the
   full operation. The host performs and verifies all resource effects. */
int iiresource_coordinate_selected_purge(const iiresource_purge_request *request, iiresource_purge_decision *decisions,
                                         size_t capacity, iiresource_purge_summary *summary);

#ifdef __cplusplus
}
#endif
