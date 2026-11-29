#ifdef _WIN32
#include "backup/archive.hpp"

#include <windows.h>
#include <commdlg.h>
#include <commctrl.h>
#include <shlobj.h>

#include <filesystem>
#include <initializer_list>
#include <memory>
#include <string>
#include <thread>

namespace {

constexpr int kSource = 101;
constexpr int kArchive = 102;
constexpr int kDestination = 103;
constexpr int kName = 104;
constexpr int kPassword = 105;
constexpr int kLog = 106;
constexpr int kProgress = 107;
constexpr int kBackup = 201;
constexpr int kRestore = 202;
constexpr int kList = 203;
constexpr int kVerify = 204;
constexpr int kSourceBrowse = 301;
constexpr int kArchiveOpen = 302;
constexpr int kArchiveSave = 303;
constexpr int kDestinationBrowse = 304;
constexpr UINT kFinished = WM_APP + 1;

HWND g_source{};
HWND g_archive{};
HWND g_destination{};
HWND g_name{};
HWND g_password{};
HWND g_log{};
HWND g_progress{};
HFONT g_font{};
bool g_busy{};

struct Task {
    int action{};
    std::wstring source;
    std::wstring archive;
    std::wstring destination;
    std::wstring name;
    std::wstring password;
};

std::wstring read_text(HWND control) {
    const int length = GetWindowTextLengthW(control);
    std::wstring value(static_cast<std::size_t>(length) + 1, L'\0');
    GetWindowTextW(control, value.data(), length + 1);
    value.resize(static_cast<std::size_t>(length));
    return value;
}

std::string utf8(const std::wstring& value) {
    if (value.empty()) return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, value.data(),
                                           static_cast<int>(value.size()),
                                           nullptr, 0, nullptr, nullptr);
    std::string result(static_cast<std::size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(),
                        static_cast<int>(value.size()), result.data(),
                        length, nullptr, nullptr);
    return result;
}

std::wstring wide(const std::string& value) {
    if (value.empty()) return {};
    UINT code_page = CP_UTF8;
    int length = MultiByteToWideChar(code_page, MB_ERR_INVALID_CHARS,
                                     value.data(), static_cast<int>(value.size()),
                                     nullptr, 0);
    if (length == 0) {
        code_page = CP_ACP;
        length = MultiByteToWideChar(code_page, 0, value.data(),
                                     static_cast<int>(value.size()), nullptr, 0);
    }
    if (length == 0) return L"Unable to display error text";
    std::wstring result(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(code_page, 0, value.data(),
                        static_cast<int>(value.size()), result.data(), length);
    return result;
}

void append_log(const std::wstring& message) {
    const auto end = GetWindowTextLengthW(g_log);
    SendMessageW(g_log, EM_SETSEL, static_cast<WPARAM>(end),
                 static_cast<LPARAM>(end));
    const std::wstring line = message + L"\r\n";
    SendMessageW(g_log, EM_REPLACESEL, FALSE,
                 reinterpret_cast<LPARAM>(line.c_str()));
}

HWND control(HWND parent, const wchar_t* cls, const wchar_t* caption,
             DWORD style, int x, int y, int width, int height, int id) {
    HWND result = CreateWindowExW(0, cls, caption,
                                  WS_CHILD | WS_VISIBLE | style,
                                  x, y, width, height, parent,
                                  reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                  GetModuleHandleW(nullptr), nullptr);
    SendMessageW(result, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
    return result;
}

std::wstring pick_folder(HWND parent) {
    BROWSEINFOW info{};
    info.hwndOwner = parent;
    info.lpszTitle = L"Select a directory";
    info.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    const auto item = std::unique_ptr<ITEMIDLIST, decltype(&CoTaskMemFree)>(
        SHBrowseForFolderW(&info), CoTaskMemFree);
    if (!item) return {};
    wchar_t buffer[MAX_PATH]{};
    if (!SHGetPathFromIDListW(item.get(), buffer)) return {};
    return buffer;
}

std::wstring pick_archive(HWND parent, bool save) {
    wchar_t file[MAX_PATH]{};
    const auto existing = read_text(g_archive);
    if (existing.size() < MAX_PATH) {
        existing.copy(file, existing.size());
    }
    OPENFILENAMEW info{};
    info.lStructSize = sizeof(info);
    info.hwndOwner = parent;
    info.lpstrFilter = L"BackupMaster archives\0*.bkm\0All files\0*.*\0\0";
    info.lpstrFile = file;
    info.nMaxFile = MAX_PATH;
    info.lpstrDefExt = L"bkm";
    info.Flags = OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    const BOOL accepted = save ? GetSaveFileNameW(&info) : GetOpenFileNameW(&info);
    return accepted ? std::wstring(file) : std::wstring();
}

std::wstring run_task(const Task& task) {
    backup::ArchiveService service;
    const std::filesystem::path archive(task.archive);
    const auto password = utf8(task.password);
    if (task.action == kBackup) {
        if (task.source.empty() || task.archive.empty())
            return L"错误：请选择源目录和新的归档路径。";
        backup::BackupOptions options;
        options.archive = archive;
        options.password = password;
        if (!task.name.empty()) options.filter.names.push_back(utf8(task.name));
        service.backup(std::filesystem::path(task.source), options);
        return L"备份完成：" + task.archive;
    }
    if (task.archive.empty()) return L"错误：请选择归档。";
    if (task.action == kVerify) {
        service.verify(archive, password);
        return L"归档校验通过。";
    }
    if (task.action == kList) {
        const auto entries = service.list(archive, password);
        std::wstring lines = L"归档条目数：" +
                             std::to_wstring(entries.size()) + L"\r\n";
        for (const auto& entry : entries) {
            lines += wide(entry.path) + L"  (" + std::to_wstring(entry.size) +
                     L" bytes)\r\n";
        }
        return lines;
    }
    if (task.destination.empty()) return L"错误：请选择恢复目录。";
    backup::RestoreOptions options;
    options.password = password;
    const auto result = service.restore(archive,
                                        std::filesystem::path(task.destination),
                                        options);
    std::wstring lines = L"恢复完成：" + task.destination;
    for (const auto& warning : result.warnings) {
        lines += L"\r\n警告：" + wide(warning);
    }
    return lines;
}

void begin_task(HWND window, int action) {
    if (g_busy) return;
    Task task{action, read_text(g_source), read_text(g_archive),
              read_text(g_destination), read_text(g_name), read_text(g_password)};
    g_busy = true;
    SendMessageW(g_progress, PBM_SETMARQUEE, TRUE, 40);
    for (const int id : {kBackup, kRestore, kList, kVerify}) {
        EnableWindow(GetDlgItem(window, id), FALSE);
    }
    append_log(L"正在执行…");
    std::thread([window, task = std::move(task)] {
        auto result = std::make_unique<std::wstring>();
        try {
            *result = run_task(task);
        } catch (const std::exception& error) {
            *result = L"错误：" + wide(error.what());
        }
        if (PostMessageW(window, kFinished, 0,
                         reinterpret_cast<LPARAM>(result.get()))) {
            result.release();
        }
    }).detach();
}

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam,
                             LPARAM lparam) {
    switch (message) {
    case WM_CREATE:
        control(window, L"STATIC", L"源目录", 0, 22, 24, 160, 26, 0);
        g_source = control(window, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL,
                           185, 20, 585, 28, kSource);
        control(window, L"BUTTON", L"浏览", 0, 782, 20, 98, 28, kSourceBrowse);
        control(window, L"STATIC", L"归档 (.bkm)", 0, 22, 76, 160, 26, 0);
        g_archive = control(window, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL,
                            185, 72, 585, 28, kArchive);
        control(window, L"BUTTON", L"打开", 0, 782, 72, 98, 28, kArchiveOpen);
        control(window, L"BUTTON", L"另存为", 0, 885, 72, 90, 28, kArchiveSave);
        control(window, L"STATIC", L"恢复目录", 0, 22, 128, 160, 26, 0);
        g_destination = control(window, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL,
                                185, 124, 585, 28, kDestination);
        control(window, L"BUTTON", L"浏览", 0, 782, 124, 98, 28,
                kDestinationBrowse);
        control(window, L"STATIC", L"名称筛选", 0, 22, 180, 160, 26, 0);
        g_name = control(window, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL,
                         185, 176, 270, 28, kName);
        control(window, L"STATIC", L"密码（可选）", 0, 480, 180, 165, 26, 0);
        g_password = control(window, L"EDIT", L"", WS_BORDER | ES_PASSWORD |
                             ES_AUTOHSCROLL, 650, 176, 320, 28, kPassword);
        control(window, L"BUTTON", L"备份", 0, 185, 236, 160, 38, kBackup);
        control(window, L"BUTTON", L"恢复", 0, 360, 236, 160, 38, kRestore);
        control(window, L"BUTTON", L"列表", 0, 535, 236, 160, 38, kList);
        control(window, L"BUTTON", L"校验", 0, 710, 236, 160, 38, kVerify);
        g_log = control(window, L"EDIT", L"就绪：请选择路径和操作。\r\n",
                         WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY |
                         ES_AUTOVSCROLL, 22, 326, 948, 304, kLog);
        g_progress = control(window, PROGRESS_CLASSW, L"", PBS_MARQUEE,
                             22, 296, 948, 17, kProgress);
        return 0;
    case WM_COMMAND: {
        const int action = LOWORD(wparam);
        if (action == kSourceBrowse || action == kDestinationBrowse) {
            const auto value = pick_folder(window);
            if (!value.empty()) SetWindowTextW(action == kSourceBrowse ? g_source :
                                                g_destination, value.c_str());
        } else if (action == kArchiveOpen || action == kArchiveSave) {
            const auto value = pick_archive(window, action == kArchiveSave);
            if (!value.empty()) SetWindowTextW(g_archive, value.c_str());
        } else if (action >= kBackup && action <= kVerify) {
            begin_task(window, action);
        }
        return 0;
    }
    case kFinished: {
        const std::unique_ptr<std::wstring> result(
            reinterpret_cast<std::wstring*>(lparam));
        append_log(*result);
        g_busy = false;
        SendMessageW(g_progress, PBM_SETMARQUEE, FALSE, 0);
        for (const int id : {kBackup, kRestore, kList, kVerify}) {
            EnableWindow(GetDlgItem(window, id), TRUE);
        }
        return 0;
    }
    case WM_CLOSE:
        if (g_busy) {
            MessageBoxW(window, L"请等待当前任务完成。",
                        L"BackupMaster", MB_OK | MB_ICONINFORMATION);
            return 0;
        }
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(window, message, wparam, lparam);
    }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    INITCOMMONCONTROLSEX common_controls{sizeof(INITCOMMONCONTROLSEX), ICC_PROGRESS_CLASS};
    InitCommonControlsEx(&common_controls);
    g_font = CreateFontW(-19, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                         CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                         DEFAULT_PITCH, L"Microsoft YaHei UI");
    const wchar_t* class_name = L"BackupMasterWindow";
    WNDCLASSW window_class{};
    window_class.lpfnWndProc = window_proc;
    window_class.hInstance = instance;
    window_class.lpszClassName = class_name;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    if (!RegisterClassW(&window_class)) return 1;
    HWND window = CreateWindowExW(0, class_name, L"BackupMaster 0.6.0",
                                  WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
                                  CW_USEDEFAULT, 1010, 705, nullptr, nullptr,
                                  instance, nullptr);
    if (!window) return 1;
    ShowWindow(window, show);
    UpdateWindow(window);
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (g_font) DeleteObject(g_font);
    return static_cast<int>(message.wParam);
}
#endif
