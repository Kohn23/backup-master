# BackupMaster 测试报告（v0.6.0）

## 环境、方法与判定

加密基线为提交 `ebc2e72` 的 v0.5.0；GUI 与交付改动组成 v0.6.0。Windows 使用 MinGW-w64 G++ 14.2、
CMake 4.2、CTest；自动测试位于 `tests/archive_tests.cpp`，每次在唯一系统
临时目录运行。判定标准是构建无 C++ 编译警告、CTest 全通过、CLI 往返恢复
逐文件内容相同。源码测试采用断言，任何异常都会使测试进程失败。

## 范围与追踪

| 需求 | 测试依据 |
|---|---|
| R-01 | 归档重名、筛选、源树内输出拒绝 |
| R-02 | 大段重复数据压缩率与恢复内容比较；普通数据往返 |
| R-03 | v1/v2/v3/v4 列表和引用目标断言 |
| R-04 | 危险路径、未知类型和版本、异常元数据、截断、校验失败、尾随数据、畸形 RLE |
| R-05 | 恢复数据错误回滚；元数据 best-effort、strict、none 模式 |
| R-06 | 手工构造的旧版归档与 v4 往返 |
| R-07 | 加密往返、随机盐差异、错误密码、缺少密码、头部和后续块篡改、截断、尾随数据及 CLI 标准输入密码流程 |
| R-08 | 符号链接、目录联接、硬链接目标约束、损坏引用和恢复测试 |
| R-09 | 元数据捕获恢复和三种恢复模式测试 |
| R-10 | 单类、重复、组合、目录剪枝、依赖补齐、排除冲突测试 |
| R-11 | 默认归档名和同秒重名测试 |
| R-12 | CLI 参数及运行错误码检查 |
| R-13 | 手工构造旧版本归档、v4/v5 往返 |
| R-14 | 实际启动 Windows GUI，输入加密归档和密码，校验、列表结果与 CLI 一致；构建目标通过 |

详细的需求—设计—测试对应关系见 `traceability.md`。

自动测试位于 `tests/archive_tests.cpp`，由 `build.ps1` 调用 CTest。测试在唯一系统临时
目录中运行。Windows 符号链接创建测试在没有相应权限时跳过；其余类型按平台能力测试。
压缩编码在 64 KiB 输入块上独立运行，恢复时以头部原始长度为硬上限。

## 本次执行结果

- Windows MinGW Debug：`./build.ps1` 编译无告警，CTest 全部通过。
- 独立加密测试向量：使用 Python `hashlib.pbkdf2_hmac` 与 `cryptography`
  AESGCM 生成固定 v5 字节，仅以字节常量纳入 C++ 测试；Windows 解密、列出、
  校验及恢复内容均通过。Python 库不是项目构建或运行依赖。
- Windows MinGW Release：`./build.ps1 -Configuration Release` 编译无告警，CTest 全部通过。
- Ubuntu WSL Debug：CMake 编译和 CTest 全部通过；Windows 与 WSL 文件时钟略有偏差，
  Make 提示 clock skew，未出现 C++ 编译告警。
- Ubuntu WSL Release（v0.6.0）：CMake 构建与 CTest 1/1 通过；Windows 专属 GUI
  未在 Linux 构建。
- CLI：对 `docs` 执行 backup、verify、list、restore，并逐文件比较 SHA-256，结果一致。
- Windows 加密 CLI：使用 `--password-stdin` 完成 backup、verify、list、restore，
  恢复内容逐文件哈希一致。
- Windows GUI：实际窗口打开后，输入加密归档和密码；`Verify` 显示校验通过，
  `List` 显示 3 个条目。另经 GUI 创建普通归档并恢复，两个文件的 SHA-256
  均与源文件一致，空目录存在。元数据尽力模式返回警告。精确进度与取消机制尚未实现。
- v0.6.0 Release ZIP：解压到唯一临时目录，仅使用包内程序和运行库，执行备份、
  校验和恢复，文件 SHA-256 一致；包内同时包含 GUI 程序。此项是干净目录测试，
  不能代替独立新机器安装验证。
- GUI 加密演示录屏：实际窗口执行备份、列表、校验和恢复；录屏后两个文件的
  SHA-256 与源文件一致，空目录存在；视频时长 154 秒。元数据警告对应当前
  用户权限不足，内容恢复成功。

## 缺陷与剩余验证

本次未发现未关闭的功能性缺陷。Windows 符号链接测试在系统无创建权限时跳过；
Linux 尚无 v5 加密实现。独立新机器安装、长路径及大规模小文件的性能测试尚未
完成，不将其记录为已通过。威胁模型不涵盖弱密码和整份旧归档替换。
