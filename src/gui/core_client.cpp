#include "core_client.h"
#include <memory>
#include <windows.h>

void TaskOptions::clearPassword() noexcept {
    if (!password.isEmpty()) SecureZeroMemory(password.data(), size_t(password.size()));
    password.clear();
}

CoreClient::~CoreClient() {
    if (worker) {
        cancelCurrent();
        worker->wait();
        delete worker;
    }
    bm_cancel_destroy(token);
}

void CoreClient::cancelCurrent() {
    bm_cancel_request(token);
}

void CoreClient::onProgress(const bm_progress* info, void* context) {
    try {
        auto self = static_cast<CoreClient*>(context);
        int percent = info->total_bytes ? int(info->processed_bytes * 100.0 / info->total_bytes) : -1;
        emit self->progress(info->phase, percent, QString::fromUtf8(info->current_path));
    } catch (...) {
        static_cast<CoreClient*>(context)->cancelCurrent();
    }
}

void CoreClient::runBackup(QString sourceRoot, QString archivePath, OptionsPtr options) {
    start(true, sourceRoot, archivePath, options);
}

void CoreClient::runRestore(QString archivePath, QString destDir, OptionsPtr options) {
    start(false, archivePath, destDir, options);
}

void CoreClient::start(bool backup, QString first, QString second, OptionsPtr settings) {
    if (busy()) return;
    token = bm_cancel_create();
    if (!token) {
        emit taskFinished(BM_ERR_INTERNAL, "无法创建取消句柄，请重试。", {});
        return;
    }
    struct Result {
        int code = BM_ERR_INTERNAL;
        QString message, archive;
    };
    auto result = std::make_shared<Result>();
    worker = QThread::create([this, backup, a = first.toUtf8(), b = second.toUtf8(), settings, result] {
        bm_error error{};
        try {
            if (backup) {
                bm_backup_options options{sizeof(options), a.constData(), b.constData(), settings->policy};
                std::vector<bm_filter> filters;
                for (auto& pair : settings->filters) filters.push_back({pair.first.constData(), pair.second.constData()});
                options.filters = filters.data();
                options.filter_count = uint32_t(filters.size());
                options.compression = settings->compression;
                if (!settings->password.isEmpty()) options.password = settings->password.constData();
                bm_backup_result saved{};
                saved.struct_size = sizeof(saved);
                result->code = bm_backup_execute(&options, &saved, onProgress, this, token, &error);
                std::unique_ptr<void, decltype(&bm_free)> owner(saved.archive_path, bm_free);
                if (!result->code) {
                    result->archive = QString::fromUtf8(saved.archive_path);
                    result->message = QString("备份成功，共 %1 项，%2 字节。\n%3")
                        .arg(saved.entry_count).arg(saved.data_bytes).arg(result->archive);
                }
            } else {
                bm_restore_options options{sizeof(options), a.constData(), b.constData()};
                options.metadata_mode = settings->metadata;
                if (!settings->password.isEmpty()) options.password = settings->password.constData();
                bm_restore_result restored{};
                restored.struct_size = sizeof(restored);
                result->code = bm_restore_execute(&options, &restored, onProgress, this, token, &error);
                std::unique_ptr<void, decltype(&bm_free)> owner(restored.rollback, bm_free);
                if (!result->code) {
                    result->message = QString("还原成功，共 %1 个文件、%2 个目录。\n%3")
                        .arg(restored.file_count).arg(restored.directory_count).arg(QString::fromUtf8(b));
                }
                std::unique_ptr<void, decltype(&bm_free)> warnings(restored.warnings, bm_free);
                if (restored.warnings) {
                    for (uint64_t i = 0; i < restored.warnings->count; ++i) {
                        auto& item = restored.warnings->items[i];
                        result->message += QString("\n元数据警告 %1：%2").arg(QString::fromUtf8(item.path),
                                                                          QString::fromUtf8(item.reason));
                    }
                }
                if (restored.rollback) {
                    for (uint64_t i = 0; i < restored.rollback->count; ++i) {
                        auto& item = restored.rollback->items[i];
                        result->message += QString("\n残留 %1：%2").arg(QString::fromUtf8(item.path),
                                                                      QString::fromUtf8(item.reason));
                    }
                }
            }
            if (result->code) {
                result->message.prepend(QString::fromUtf8(error.message));
                if (result->code != BM_ERR_CANCELLED) {
                    result->message += "\n请检查路径、文件状态与访问权限后重试。";
                }
            }
        } catch (...) {
            result->code = BM_ERR_INTERNAL;
            result->message = "无法显示任务结果，请检查目标目录。";
        }
        settings->clearPassword();
    });
    connect(worker, &QThread::finished, this, [this, result] {
        worker->wait();
        delete worker;
        worker = nullptr;
        bm_cancel_destroy(token);
        token = nullptr;
        emit taskFinished(result->code, result->message, result->archive);
    }, Qt::QueuedConnection);
    worker->start();
}
