#include <backup/core.h>
#include <stddef.h>

int exercise_c_api(void) {
    bm_error error = {BM_OK, {0}};
    bm_cancel_t token = bm_cancel_create();
    if (!token || !bm_version()) {
        bm_cancel_destroy(token);
        return BM_ERR_INTERNAL;
    }
    bm_cancel_request(token);
    bm_cancel_destroy(token);
    bm_free(NULL);
    return error.code;
}
