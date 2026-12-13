# BackupMaster 系统设计（v0.6.0）

## 模块职责

- `archive_service`：备份、列表、校验、恢复的任务编排和失败回滚。
- `archive_format`：v1/v2/v3/v4 小端序编解码、长度上限和流式校验。
- `compression`：逐块 RLE 编解码及解压输出上限检查。
- `crypto`：Windows CNG 密码派生、分块 AES-GCM 流式封装和认证。
- `scanner` 与 `filter`：不跟随重解析点地扫描源树，组合筛选并补齐依赖。
- `metadata`：Windows 时间、属性、owner、primary group 和 DACL 的捕获、编码与恢复。
- `symlink` 与 `special_files`：符号链接、目录联接、文件 ID 和硬链接的平台操作。
- `manifest`：重复路径、父子关系、引用类型、目标存在性和引用环校验。
- `gui_main`：Windows 原生窗口、路径选择、后台任务与状态日志；直接调用核心 API。

```mermaid
flowchart LR
    CLI --> Service[ArchiveService]
    GUI --> Service
    Service --> Scanner
    Scanner --> Filter
    Scanner --> Metadata
    Scanner --> Links[Symlink / Junction / Hardlink]
    Service --> Format[Archive format v1-v4]
    Service --> Compression[RLE codec]
    Service --> Crypto[v5 authenticated stream]
    Format --> Manifest
    Service --> Metadata
    Service --> Links
```

```mermaid
classDiagram
    class ArchiveService {
      +backup(source, options)
      +restore(archive, destination, options)
      +list(archive, password)
      +verify(archive, password)
    }
    class BackupOptions {
      +archive
      +filter
      +preserve_metadata
      +password
    }
    class RestoreOptions {
      +metadata_mode
      +password
    }
    ArchiveService ..> BackupOptions
    ArchiveService ..> RestoreOptions
    ArchiveService ..> CompressionCodec
    ArchiveService ..> CryptoStream
```

## 任务时序与异常策略

GUI 在界面线程读取参数，工作线程调用 `ArchiveService`；完成后用窗口消息把结果
交回界面线程，追加日志并停止不定进度条。任务执行期间禁用四个操作按钮，且禁止
关闭窗口，避免工作线程访问已经销毁的窗口。GUI 的错误由工作线程捕获并显示；
归档行为和回滚语义仍由核心层决定。

```mermaid
sequenceDiagram
    actor User
    participant CLI
    participant Service as ArchiveService
    participant Scanner
    participant Codec as Format/RLE/Crypto
    User->>CLI: backup source options
    CLI->>Service: backup(source, options)
    Service->>Scanner: scan and filter
    Scanner-->>Service: sorted entries
    Service->>Codec: write header and entries
    Codec-->>Service: finalized archive
    Service-->>CLI: archive path
    CLI-->>User: result or contextual error
```

备份在输出前检查源目录、归档位置及重名。扫描完成后写入归档；任一编码、读取或
文件系统失败都关闭流并删除未完成归档。恢复先读取并验证清单，随后创建目标，
`RestoreGuard` 记录目标是否预先存在；任何核心数据或严格元数据错误都清理本次
创建的内容。尽力模式仅将元数据应用失败写入 `RestoreResult.warnings`。

归档输入按外层魔数分流：`BKMASTR1` 进入 v1–v4 解析器；`BKMENC01` 在认证
解密后将内部 v4 流交给同一解析器。加密归档的 `list` 必须读取全部记录才能确认
结束标签与尾随字节，普通归档的 `list` 可以跳过普通文件载荷。

## v3 数据布局

```text
archive_header = magic[8] + version:u32 + entry_count:u64
entry_header   = type:u8 + path_size:u32 + metadata_size:u32
               + data_size:u64 + checksum:u64
entry          = entry_header + path + metadata + data
```

所有整数按小端序保存。FNV-1a 64 从元数据开始，再连续计算条目数据。`list` 可以跳过
普通文件数据；`verify` 和 `restore` 必须流式读取全部数据。元数据和引用目标都有独立
上限，所有归档路径必须为安全 UTF-8 相对路径。

Windows 元数据块带平台号和模式版本，保存四个 `FILE_BASIC_INFO` 时间、文件属性、
owner SID 文本和自相对安全描述符。安全描述符只包含 owner、primary group 和 DACL。

## v4 压缩方案

全局文件头仍为 20 字节。v4 在 v3 固定条目头末尾增加 `codec:u8`、
`original_size:u64`，固定头共 34 字节。`codec=0` 表示原样数据，此时
`original_size=data_size`；`codec=1` 仅允许普通文件，表示 RLE。其余类型
必须为原样数据。校验值继续覆盖元数据和实际存储的数据字节。

RLE 按最多 64 KiB 的输入块独立编码。控制字节 0–127 后接 1–128 字节原文；
控制字节 128–255 后接一个重复字节，重复次数为控制字节减 127。连续三个及
以上相同字节优先形成重复包。编码后不小于原文时选择 `codec=0`。写入前先
流式计算编码长度及校验值，第二遍编码写入并比较，防止源文件变化。
解码时同时限制输入消费量和输出量，最终输出必须恰等于 `original_size`。
`verify` 和 `restore` 都完整解码；`list` 仍只跳过普通文件载荷。

## v5 加密封装

威胁模型：保护归档内的路径、元数据与文件内容，检测归档字节修改、记录重排和截断。
不防止弱密码的离线猜测、整份旧归档替换、已被控制的运行主机。旧版 FNV 校验不是
认证；只有 v5 AES-GCM 标签提供篡改检测。

未加密归档继续写 v4。加密归档外层使用不同的 8 字节魔数 `BKMENC01`，随后依次写
`version:u32=5`、`iterations:u32`、`salt[16]`、`nonce_prefix[4]`、
`chunk_size:u32`。内层是完整 v4 归档数据流，先压缩再加密，不生成明文临时文件。
每个记录为 `length:u32 + ciphertext[length] + tag[16]`；最后一个记录必须是
`length=0`、独立认证标签，之后必须 EOF。块大小固定为 64 KiB。

密码按 UTF-8 字节输入，用 PBKDF2-HMAC-SHA-256 派生 32 字节密钥。每个归档由系统
安全随机数产生新盐和 nonce 前缀。第 `i` 个记录的 96 位 nonce 为前缀与小端序
`i:u64` 拼接。AES-256-GCM 的 AAD 为完整外层头、记录序号、长度及结束标记。
解密先验证当前记录标签，再把明文交给 v4 解析器。对 KDF 次数、记录长度、记录数
设置上限，拒绝未知算法、截断、尾随数据和认证失败。恢复失败沿用事务回滚。

Windows 使用系统 CNG (`bcrypt`)；Linux 暂保留编译桩并明确拒绝加密归档，避免为
课程扩展分引入第三方密码库。后续跨平台实现必须兼容此字节格式。

## 特殊文件语义

```mermaid
flowchart TD
    Scan[扫描条目] --> Detect{类型识别}
    Detect --> File[普通文件 / 文件 ID]
    Detect --> Sym[符号链接]
    Detect --> Junction[IO_REPARSE_TAG_MOUNT_POINT]
    File --> Group[筛选后按文件 ID 分组]
    Group --> Canon[首路径保存数据]
    Group --> Hard[其余路径引用首路径]
    Sym --> Dependency[验证归档内目标]
    Junction --> Dependency
```

目录联接在归档中不保存原始绝对目标，而保存源树相对目标。恢复时按“目录、文件、
硬链接、符号链接/目录联接、元数据”的顺序执行，避免写入过程经过尚未验证的链接。
任一核心恢复步骤失败都会清理本次创建的内容。

## 筛选数据流

路径排除在遍历阶段剪枝。其余路径、类型、名字、时间、owner 和尺寸条件在候选项完成
类型及必要元数据采集后组合判断：同类规则为 OR，不同类规则为 AND。随后补齐祖先
目录以及被选链接的归档内目标；显式排除不得被依赖补齐覆盖。硬链接关系只在最终选择
集合中建立。
