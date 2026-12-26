#ifndef BACKUP_CORE_H
#define BACKUP_CORE_H

#include <stdint.h>

#ifdef BM_BUILD_DLL
#define BM_API __declspec(dllexport)
#else
#define BM_API __declspec(dllimport)
#endif

#ifdef __cplusplus
extern "C" {
#endif

enum bm_error_code {
    BM_OK = 0,
    BM_ERR_INVALID_ARG = 1,
    BM_ERR_NOT_FOUND = 2,
    BM_ERR_IO = 3,
    BM_ERR_FORMAT = 4,
    BM_ERR_PASSWORD = 5,
    BM_ERR_INTEGRITY = 6,
    BM_ERR_CONFLICT = 7,
    BM_ERR_UNSUPPORTED = 8,
    BM_ERR_CANCELLED = 9,
    BM_ERR_BUSY = 10,
    BM_ERR_FILTER_EMPTY = 11,
    BM_ERR_INTERNAL = 12
};

typedef struct bm_error {
    int32_t code;
    char message[512]; /* 中文 UTF-8，含结尾的 NUL */
} bm_error;

typedef struct bm_cancel bm_cancel;
typedef bm_cancel* bm_cancel_t;

typedef struct bm_progress {
    int32_t phase; /* 0 校验 1 扫描 2 写入 3 还原 4 验证 5 清理 */
    uint64_t processed_bytes;
    uint64_t total_bytes;
    char current_path[260]; /* UTF-8 相对路径，可截断 */
} bm_progress;

/* info 仅在回调期间有效，user_data 由调用方持有。 */
typedef void (__cdecl *bm_progress_fn)(const bm_progress* info, void* user_data);

/* 库持有，卸载前有效。 */
BM_API const char* __cdecl bm_version(void);

/* 创建失败返回空指针。可跨线程重复请求，执行与请求结束后再销毁。 */
BM_API bm_cancel_t __cdecl bm_cancel_create(void);
BM_API void __cdecl bm_cancel_request(bm_cancel_t handle);
BM_API void __cdecl bm_cancel_destroy(bm_cancel_t handle);

/* 每个非空顶层动态结果整体释放一次。不得用于句柄或版本字符串。 */
BM_API void __cdecl bm_free(void* data);

#ifdef __cplusplus
}
#endif
#endif
