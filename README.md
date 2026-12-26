# BackupMaster

BackupMaster 是面向 Windows 10/11 x64 的文件备份与还原课程项目。核心库使用 C++17，通过 C 接口服务于命令行和 Qt Widgets 图形界面。

最低工具链为 Visual Studio 2019 16.11（v142）和 Windows SDK 10.0.19041.0，也可使用 VS 2022（v143）。构建需要 CMake 3.24 或更高版本、Qt 6.5 及以上的兼容 MSVC x64 套件和 vcpkg。

项目已完成需求与设计，旧实现保留在 Git 历史中。详见[需求分析](docs/requirements.md)、[系统设计](docs/design.md)和[文档构建说明](docs/README.md)。

当前版本提供核心库、命令行、图形界面框架和测试程序。命令行支持 help 和 version。备份、还原等业务命令尚未开放。

## 构建与运行

将 VCPKG_ROOT 指向已初始化的 vcpkg，CMAKE_PREFIX_PATH 指向 Qt MSVC x64 套件根目录。VS 2019 基线使用 Qt 6.5.3 MSVC 2019 x64。通过 vcpkg 清单安装 OpenSSL 和 GoogleTest。

在仓库根目录使用 PowerShell 运行以下命令。默认同时检查 Debug 和 Release。

    ./scripts/check.ps1
    ./build/v142/windows-msvc-debug/Debug/backup-master.exe --help
    ./build/v142/windows-msvc-debug/Debug/backup-master-gui.exe

单独检查环境可运行 ./scripts/preflight.ps1。使用 VS 2022 及配套 Qt 时运行 ./scripts/check.ps1 -Toolset v143。仅构建和测试一个配置时可指定 -Preset windows-msvc-debug 或 -Preset windows-msvc2022-release 等预设。构建产物位于 build 目录下对应工具集和预设的配置子目录中。

若 Windows 不允许当前账户创建符号链接，相关测试会单独标记跳过。请在有相应权限的环境复验。
