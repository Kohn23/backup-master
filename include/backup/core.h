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

enum bm_overwrite_policy {
    BM_OVERWRITE_UNIQUE = 0, BM_OVERWRITE_REPLACE = 1, BM_OVERWRITE_FAIL = 2
};

enum bm_compression { BM_NONE, BM_RLE, BM_HUFFMAN, BM_LZ77 };
enum bm_metadata_mode { BM_METADATA_DEFAULT, BM_METADATA_NONE, BM_METADATA_STRICT };

/* 字段名与 CLI 同名，省略 --。时间使用 UTC YYYY-MM-DD 或 YYYY-MM-DDThh:mm:ss。
   路径相对源目录，类型为 file/dir/symlink/hardlink/pipe/device/socket。 */
typedef struct bm_filter {
    const char* key;
    const char* value;
} bm_filter;

typedef struct bm_backup_options {
    uint32_t struct_size;
    const char* source_root;
    const char* archive_path;
    int32_t overwrite; /* 缺省 BM_OVERWRITE_UNIQUE */
    const char* password; /* NULL 表示不加密，非空密码由调用方保管并清零 */
    int32_t compression;
    uint32_t filter_count;
    const bm_filter* filters;
} bm_backup_options;

typedef struct bm_backup_result {
    uint32_t struct_size;
    char* archive_path;
    uint64_t entry_count;
    uint64_t data_bytes;
} bm_backup_result;

typedef struct bm_restore_options {
    uint32_t struct_size;
    const char* archive_path;
    const char* dest_dir;
    const char* password;
    int32_t metadata_mode;
} bm_restore_options;

typedef struct bm_residual_item {
    const char* path;
    const char* reason;
} bm_residual_item;

typedef struct bm_rollback_report {
    uint32_t struct_size;
    uint64_t count;
    const bm_residual_item* items;
} bm_rollback_report;

typedef struct bm_restore_result {
    uint32_t struct_size;
    uint64_t file_count;
    uint64_t directory_count;
    uint64_t link_count;
    bm_rollback_report* rollback;
    bm_rollback_report* warnings; /* 元数据警告，使用 bm_free 整体释放 */
} bm_restore_result;

/* 同步调用。options、result 必填，先清零并设置 struct_size。输入与回调上下文保持至返回。
   回调、取消句柄和错误输出可为空。返回后对 archive_path、rollback 各调用一次 bm_free，
   包括失败时的非空报告。报告内的子项与字符串无需单独释放。 */
BM_API int32_t __cdecl bm_backup_execute(const bm_backup_options* options, bm_backup_result* result,
    bm_progress_fn callback, void* user_data, bm_cancel_t cancel, bm_error* error);
BM_API int32_t __cdecl bm_restore_execute(const bm_restore_options* options, bm_restore_result* result,
    bm_progress_fn callback, void* user_data, bm_cancel_t cancel, bm_error* error);

#ifdef __cplusplus
}
#endif
#endif
