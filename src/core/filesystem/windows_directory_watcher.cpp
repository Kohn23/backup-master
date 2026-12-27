#include "windows_directory_watcher.h"
#include "core/common/error.h"

namespace bm {

void WindowsDirectoryWatcher::issue() {
    operation = {};
    operation.hEvent = event.get();
    ResetEvent(event.get());
    DWORD filters = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME |
                    FILE_NOTIFY_CHANGE_ATTRIBUTES | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE;
    if (!ReadDirectoryChangesW(directory.get(), buffer.data(), DWORD(buffer.size()), TRUE,
                               filters, nullptr, &operation, nullptr)) {
        fileError({}, "监测目录变化", GetLastError());
    }
}

void WindowsDirectoryWatcher::start(const std::string& path, std::function<void(DWORD)> callback) {
    if (thread.joinable() || !callback) throw Error(ErrorCode::INVALID_ARG, "监测状态无效");
    auto guard = FileSystemAdapter{}.lockDirectory(path, FILE_LIST_DIRECTORY);
    auto name = FileSystemAdapter::nativeName(path);
    HANDLE raw = CreateFileW(name.c_str(), FILE_LIST_DIRECTORY,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_OVERLAPPED, nullptr);
    if (raw == INVALID_HANDLE_VALUE) fileError(path, "打开监测目录", GetLastError());
    directory.reset(raw);
    event.reset(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    stopping.reset(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!event || !stopping) fileError(path, "创建监测事件", GetLastError());
    notify = std::move(callback);
    issue();
    try { thread = std::thread(&WindowsDirectoryWatcher::watchLoop, this); }
    catch (...) {
        CancelIoEx(directory.get(), &operation);
        DWORD n{};
        GetOverlappedResult(directory.get(), &operation, &n, TRUE);
        throw;
    }
}

void WindowsDirectoryWatcher::watchLoop() noexcept {
    HANDLE waits[]{stopping.get(), event.get()};
    DWORD transferred{};
    auto report = [&](DWORD code) {
        try { notify(code); } catch (...) {}
    };
    while (WaitForMultipleObjects(2, waits, FALSE, INFINITE) == WAIT_OBJECT_0 + 1) {
        DWORD code = GetOverlappedResult(directory.get(), &operation, &transferred, FALSE) ? 0 : GetLastError();
        // 先重新挂起监测，再通知工作线程，避免回调期间遗漏下一批事件。
        for (;;) {
            try {
                issue();
                break;
            } catch (...) {
                report(ERROR_READ_FAULT);
                if (WaitForSingleObject(stopping.get(), 500) != WAIT_TIMEOUT) return;
            }
        }
        report(code);
    }
    CancelIoEx(directory.get(), &operation);
    GetOverlappedResult(directory.get(), &operation, &transferred, TRUE);
}

void WindowsDirectoryWatcher::stop() noexcept {
    if (thread.joinable()) {
        SetEvent(stopping.get());
        thread.join();
    }
    directory.reset();
    event.reset();
    stopping.reset();
    notify = {};
}

} // namespace bm
