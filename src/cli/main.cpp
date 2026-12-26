#include <backup/core.h>
#include <iostream>
#include <string_view>
#include <windows.h>

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    if (argc == 2) {
        const std::string_view arg(argv[1]);
        if (arg == "help" || arg == "--help") {
            std::cout << "用法：backup-master help | version\n";
            return 0;
        }
        if (arg == "version" || arg == "--version") {
            std::cout << bm_version() << '\n';
            return 0;
        }
    }
    std::cerr << "命令无效或暂不支持，请运行 backup-master --help。\n";
    return 2;
}
