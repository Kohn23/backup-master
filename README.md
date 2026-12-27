# BackupMaster

BackupMaster 是面向 Windows 10/11 x64 的文件备份与还原课程项目。核心库使用 C++17，通过 C 接口服务于命令行和 Qt Widgets 图形界面。

最低工具链为 Visual Studio 2019 16.11（v142）和 Windows SDK 10.0.19041.0，也可使用 VS 2022（v143）。构建需要 CMake 3.24 或更高版本、Qt 6.5 及以上的兼容 MSVC x64 套件和 vcpkg。

项目已完成需求与设计，旧实现保留在 Git 历史中。详见[需求分析](docs/requirements.md)、[系统设计](docs/design.md)和[文档构建说明](docs/README.md)。
