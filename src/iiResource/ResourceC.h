#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
int iiresource_validate_resource(const char *id,const char *display_name,const char *display_path,const char *observed_revision);
int iiresource_validate_revision(const char *id,const char *resource_id,const char *base_revision,const char *algorithm,const char *digest,int evidence);
int iiresource_validate_location(const char *id,const char *storage_id,const char *node_id,const char *locator,int availability);
int iiresource_validate_replica(const char *id,const char *resource_id,const char *revision_id,const char *location_id,const char *locator_hint,int state);
int iiresource_validate_links(const char *resource_id,const char *observed_revision,const char *revision_id,const char *revision_resource_id,
    const char *const *location_ids,size_t location_count,const char *const *replica_ids,const char *const *replica_resource_ids,
    const char *const *replica_revision_ids,size_t replica_count);
const char *iiresource_error_message(int error);
#ifdef __cplusplus
}
#endif
