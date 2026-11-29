# BackupMaster

课程交付文档：[需求说明](docs/requirements.md)、[系统设计](docs/system-design.md)、
[测试报告](docs/test-report.md)、[需求追踪表](docs/traceability.md)。

BackupMaster 是《软件开发综合实验》的数据备份项目。当前版本 `0.6.0`
实现自动 RLE 压缩和可选密码加密的单文件归档，包含 `backup`、`restore`、`list` 和
`verify` 四个命令。Windows 下支持文件/目录符号链接、目录联接、硬链接、
属主、DACL、文件属性和四类时间，并支持组合筛选备份内容。

## 后端依赖

第一版刻意保持最小依赖，以便独立实现核心逻辑，并避免第三方库影响课程扩展分。

| 依赖 | 用途 | 要求 |
|---|---|---|
| C++ 标准库 | 文件系统、二进制 I/O、容器 | C++17 |
| CMake | 构建与测试编排 | 3.20+ |
| G++/MinGW-w64 | Windows 编译器 | 支持 C++17 |
| CTest | 自动运行测试 | 随 CMake 提供 |
| Windows API | 重解析点、硬链接、安全描述符、文件时间与 CNG 加密 | Windows 系统自带 |

运行时不依赖第三方动态库。当前开发环境已具备 CMake 4.2、G++ 14.2 和
GNU Make 4.4，因此无需额外下载安装。

## 构建

在 PowerShell 中运行：

```powershell
./build.ps1
```

Release 构建：

```powershell
./build.ps1 -Configuration Release
```

生成的 CLI 与 Windows GUI 分别位于 `build-mingw/backup-master.exe` 和
`build-mingw/backup-master-gui.exe`。运行 `./package.ps1` 可生成含可执行文件、
MinGW 运行库、源码、构建脚本和文档的 Release ZIP，输出到 `dist/`。

GUI 可设置源目录、归档、恢复目录、名字 glob 和可选密码，并执行备份、恢复、
列表、校验。任务在后台运行，窗口显示运行状态与日志；当前尚无取消按钮和精确
进度百分比。恢复元数据采用默认 `best-effort` 模式。GUI 不会覆盖已有归档。
答辩材料位于 `dist/submission/BackupMaster-0.6.0-defense.pptx` 与
`dist/submission/BackupMaster-0.6.0-demo.mp4`；最终视频为实际 GUI 操作录屏，
展示加密备份、列表、校验和恢复，时长 154 秒，当前为静音版。

## 使用

```powershell
# 将目录备份为一个归档文件；为防误覆盖，归档文件必须不存在
./build-mingw/backup-master.exe backup <源目录> [归档文件.bkm]

# Windows：交互输入并确认密码，生成加密归档
./build-mingw/backup-master.exe backup data secret.bkm --encrypt

# 组合筛选；同类条件为“或”，不同类条件为“且”
./build-mingw/backup-master.exe backup data selected.bkm `
  --include-path "docs/**" --name "*.txt" `
  --modified-after "2026-01-01T00:00:00Z" `
  --min-size 1KiB --max-size 10MiB

# 查看归档内容
./build-mingw/backup-master.exe list <归档文件.bkm>

# 校验格式和每个文件的数据完整性
./build-mingw/backup-master.exe verify <归档文件.bkm>

# 恢复到不存在或为空的目录
./build-mingw/backup-master.exe restore <归档文件.bkm> <目标目录> `
  [--metadata best-effort|strict|none]
```

加密归档的 `list`、`verify`、`restore` 会提示输入密码；自动化可在各命令末尾使用
`--password-stdin` 从标准输入读取一行密码。备份时配合 `--encrypt --password-stdin`。
密码按 UTF-8 字节处理，允许 1–4096 字节；请妥善保存，遗忘后无法恢复归档。
不要把密码写在命令参数中。Linux 当前可以读取旧版和未加密 v4 归档，加密归档返回
明确的不支持错误。

命令成功返回 `0`，参数错误返回 `2`，归档、文件系统或校验错误返回 `1`。

`backup` 的归档参数可以省略。省略时，程序会在当前工作目录的 `backup`
子目录中生成类似 `backup-20260818-143000.bkm` 的文件；同一秒内重名时会
自动追加数字后缀。

备份筛选选项可以重复：

- `--include-path`、`--exclude-path`：路径 glob，`*` 和 `?` 不跨越 `/`，`**`
  可以跨目录；匹配区分大小写。
- `--type`：`file`、`directory`、`file-symlink`、`directory-symlink`、
  `junction` 或 `hardlink`。
- `--name`：只匹配最后一个路径组件。
- `--created-after/before`、`--modified-after/before`、
  `--accessed-after/before`：UTC 时间 `YYYY-MM-DDTHH:MM:SSZ`；after 包含
  边界，before 不包含边界。
- `--owner`：Windows SID 或可解析的账户名。
- `--min-size`、`--max-size`：字节数或带 `B`、`KiB`、`MiB`、`GiB` 后缀。

排除规则优先级最高。被选中的符号链接或目录联接会自动补齐归档内目标和祖先目录；
若目标被显式排除则备份失败。没有条目匹配时不会生成空归档。

## 归档格式 v4

所有整数使用小端序。程序写入 v4，并继续读取 v1、v2 和 v3 归档：

```text
文件头：魔数 "BKMASTR1" + 版本号 + 条目数

v4 条目：类型(u8) + 路径长度(u32) + 元数据长度(u32)
        + 存储长度(u64) + FNV-1a 64 校验值(u64)
        + 压缩算法(u8) + 原始长度(u64)
        + UTF-8 相对路径 + 元数据 + 条目数据
```

类型 `1` 到 `6` 分别表示普通文件、目录、文件符号链接、目录符号链接、目录联接和
硬链接。引用型条目使用数据区保存 UTF-8 目标路径；校验值覆盖元数据和条目数据。
每个 v4 条目的固定开销为 34 字节，不含路径、元数据和数据。

普通文件自动尝试逐块 RLE 压缩；编码后不小于原文时原样保存。算法编号 0 是原样数据，
编号 1 是 RLE。解码时严格限制输出到头部声明的原始长度。`list` 的 SIZE 列显示
原始文件大小。压缩格式与边界检查详见 `docs/system-design.md`。

符号链接和目录联接目标必须对应归档中的条目。目录联接只接受源树内目标，恢复时
重映射到新目标目录；硬链接只引用归档中的普通文件。程序拒绝路径穿越、外部联接、
引用循环、重复路径、未知类型、异常长度、截断、尾随数据和校验失败。

Windows 元数据包括创建、访问、修改、变更时间，文件属性，以及包含 owner、primary
group 和 DACL 的自相对安全描述符，不保存 SACL。默认恢复模式是 `best-effort`：
内容成功恢复，无法应用的元数据输出警告；`strict` 将其视为失败并回滚，`none` 跳过
元数据。符号链接创建仍可能需要开发者模式或相应权限。

FNV-1a 用于发现未加密归档的意外损坏，不属于密码学安全哈希；v5 加密封装通过
AES-GCM 标签认证归档数据。

## 加密归档 v5

未加密归档继续写 v4。加密归档使用 `BKMENC01` 外层封装，完整的 v4 归档流在压缩后
分块使用 AES-256-GCM 加密，路径、元数据与文件内容都不以明文保存。每份归档使用
新的随机盐，PBKDF2-HMAC-SHA-256 以 600,000 次迭代派生密钥；每块具有独立认证
标签，头部、顺序和结束标记均受认证。`list` 也会完整读取并认证加密流，因此比
未加密归档的列表操作慢。密码错误、篡改、截断及尾随数据会使操作失败。

加密保护不解决弱密码的离线猜测或整份旧归档被替换的问题。当前仅 Windows CNG
提供加密实现，不引入第三方库；格式细节见 `docs/system-design.md`。

## 当前边界

- 非 Windows 平台可以构建并处理普通文件及现有便携类型，但 Windows 安全描述符和
  目录联接只能在 Windows 上恢复。
- 设备文件以及符号链接、目录联接之外的重解析点不受支持。
- 筛选和归档路径匹配区分大小写，包括 Windows。
- 尚未实现增量备份、定时备份和实时备份。
- 备份过程中若源文件发生变化，任务会失败并删除未完成归档。
- 归档输出必须位于源目录之外；包含源树内输出的备份请求会失败。
