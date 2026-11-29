# BackupMaster v0.6.0 需求—设计—测试追踪表

本表按 `requirements.md` 的编号追踪。代码位置是模块级定位；测试入口为
`tests/archive_tests.cpp`，CLI 验证步骤记于 `test-report.md`。

| 需求 | 设计与实现 | 验证 | 状态 |
|---|---|---|---|
| R-01 | `scanner.cpp`、`archive_service.cpp`；归档位置和重名检查 | 基本往返、源目录内输出、重名 | 已验证 |
| R-02 | `compression.cpp`；64 KiB RLE、尺寸上限 | 重复与不可压缩数据往返、畸形 RLE | 已验证 |
| R-03 | `archive_format.cpp`、`archive_service.cpp`；清单读取 | 列表数量、大小、引用目标 | 已验证 |
| R-04 | `archive_format.cpp`、`manifest.cpp`；输入边界与完整校验 | 恶意路径、类型、长度、截断、尾随、校验 | 已验证 |
| R-05 | `archive_service.cpp`；`RestoreGuard` 和分阶段恢复 | 目标非空、损坏数据回滚、元数据模式 | 已验证 |
| R-06 | `archive_format.cpp`；版本分支 | 手工构造 v1/v2/v3，v4 往返 | 已验证 |
| R-07 | `crypto.cpp`；CNG PBKDF2/AES-GCM，v5 外层 | 独立向量、密码错误、篡改、截断、CLI 往返 | Windows 已验证 |
| R-08 | `special_files.cpp`、`symlink.cpp`、`manifest.cpp` | 链接与联接目标/类型/环、硬链接 ID | Windows 已验证，符号链接依系统权限 |
| R-09 | `metadata.cpp`、`archive_service.cpp` | 时间/owner/DACL、三种恢复模式 | Windows 已验证 |
| R-10 | `filter.cpp`、`scanner.cpp` | 六类筛选、组合、剪枝和依赖 | 已验证 |
| R-11 | `archive_service.cpp` | 默认命名与同秒重名 | 已验证 |
| R-12 | `main.cpp` | CLI 错误路径与退出码 | 已验证 |
| R-13 | `archive_format.cpp`、`crypto.cpp` | v1–v5 读取与往返 | 已验证 |
| R-14 | `gui_main.cpp` | Windows GUI 备份、恢复、加密归档列表与校验；内容哈希一致 | 已验证 |
| N-01 | `archive_service.cpp`、`compression.cpp`、`crypto.cpp` | 大文件和跨块加密测试 | 已验证 |
| N-02 | `archive_format.cpp`、`manifest.cpp` | 损坏归档矩阵 | 已验证 |
| N-03 | `CMakeLists.txt`、`build.ps1` | Windows Debug/Release、WSL Debug | 已验证 |
| N-04 | `CMakeLists.txt` | 依赖审查 | 已验证 |
| N-05 | `archive_service.cpp` | 重名、目标非空、恢复回滚 | 已验证 |
