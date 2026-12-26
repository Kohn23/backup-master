#ifndef BACKUP_CORE_H
#define BACKUP_CORE_H

#ifdef BM_BUILD_DLL
#define BM_API __declspec(dllexport)
#else
#define BM_API __declspec(dllimport)
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* 库持有，卸载前有效。 */
BM_API const char* __cdecl bm_version(void);

#ifdef __cplusplus
}
#endif
#endif
