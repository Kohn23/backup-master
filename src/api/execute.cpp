#include "adapter.h"
#include "core/operations/backup/backup_service.h"
#include "core/operations/restore/restore_service.h"

namespace bm::api {
namespace {

class CoreRuntime {
public:
    static CoreRuntime& instance() {
        static CoreRuntime runtime;
        return runtime;
    }
    TaskCoordinator tasks;
    ArchiveFactory archives;
    BackupService backups{tasks, archives};
private:
    CoreRuntime() = default;
};

template<class Options>
const char* path(const Options* input, size_t offset) {
    auto value = readField<const char*>(input, offset, nullptr);
    if (!value || !*value) throw Error(ErrorCode::INVALID_ARG, "请填写完整路径");
    return value;
}

void exportReport(const RollbackReport& report, bm_restore_result* result) {
    if (report.empty() || !hasField(result, offsetof(bm_restore_result, rollback),
                                     sizeof(bm_rollback_report*))) return;
    size_t bytes = sizeof(bm_rollback_report) + report.size() * sizeof(bm_residual_item);
    for (auto& item : report) bytes += item.path.size() + item.reason.size() + 2;
    auto block = allocateResult(bytes);
    auto out = new (block.get()) bm_rollback_report{};
    out->struct_size = sizeof(*out);
    out->count = report.size();
    auto items = reinterpret_cast<bm_residual_item*>(out + 1);
    out->items = items;
    auto cursor = reinterpret_cast<char*>(items + report.size());
    auto copy = [&](const std::string& text) {
        char* start = cursor;
        std::memcpy(cursor, text.c_str(), text.size() + 1);
        cursor += text.size() + 1;
        return start;
    };
    for (auto& item : report) {
        new (items++) bm_residual_item{copy(item.path), copy(item.reason)};
    }
    result->rollback = out;
    block.release();
}

} // namespace
} // namespace bm::api

int32_t __cdecl bm_backup_execute(const bm_backup_options* options, bm_backup_result* result,
        bm_progress_fn callback, void* userData, bm_cancel_t cancel, bm_error* error) {
    using namespace bm;
    using namespace bm::api;
    return invoke(error, [&] {
        if (!result || result->struct_size < sizeof(uint32_t)) {
            throw Error(ErrorCode::INVALID_ARG, "备份结果结构无效");
        }
        auto source = path(options, offsetof(bm_backup_options, source_root));
        auto target = path(options, offsetof(bm_backup_options, archive_path));
        auto policy = readField<int32_t>(options, offsetof(bm_backup_options, overwrite), BM_OVERWRITE_UNIQUE);
        if (policy < BM_OVERWRITE_UNIQUE || policy > BM_OVERWRITE_FAIL) {
            throw Error(ErrorCode::INVALID_ARG, "覆盖策略无效");
        }
        // 在归档提交前预留 Windows 长路径所需的 UTF-8 空间。
        constexpr size_t capacity = 32768 * 3 + 1;
        bool wantsPath = hasField(result, offsetof(bm_backup_result, archive_path), sizeof(char*));
        auto block = wantsPath ? allocateResult(capacity) : ResultBlock(nullptr, &bm_free);
        CancelToken local;
        auto progress = makeProgress(callback, userData);
        auto saved = CoreRuntime::instance().backups.backup({source, target, OverwritePolicy(policy)},
                                                            progress, cancel ? cancel->token : local);
        if (wantsPath) {
            appendUtf8(static_cast<char*>(block.get()), capacity, saved.archivePath);
            result->archive_path = static_cast<char*>(block.release());
        }
        writeField(result, offsetof(bm_backup_result, entry_count), saved.entryCount);
        writeField(result, offsetof(bm_backup_result, data_bytes), saved.dataBytes);
    });
}

int32_t __cdecl bm_restore_execute(const bm_restore_options* options, bm_restore_result* result,
        bm_progress_fn callback, void* userData, bm_cancel_t cancel, bm_error* error) {
    using namespace bm;
    using namespace bm::api;
    return invoke(error, [&] {
        if (!result || result->struct_size < sizeof(uint32_t)) {
            throw Error(ErrorCode::INVALID_ARG, "还原结果结构无效");
        }
        auto archive = path(options, offsetof(bm_restore_options, archive_path));
        auto dest = path(options, offsetof(bm_restore_options, dest_dir));
        CancelToken local;
        auto progress = makeProgress(callback, userData);
        RestoreService service(CoreRuntime::instance().archives);
        try {
            auto restored = service.restore({archive, dest}, progress, cancel ? cancel->token : local);
            writeField(result, offsetof(bm_restore_result, file_count), restored.files);
            writeField(result, offsetof(bm_restore_result, directory_count), restored.directories);
            writeField(result, offsetof(bm_restore_result, link_count), restored.links);
        } catch (...) {
            // 报告分配失败也不能覆盖触发回滚的原始异常。
            try { exportReport(service.rollbackReport(), result); } catch (...) {}
            throw;
        }
    });
}
