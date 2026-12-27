#pragma once

#include <backup/core.h>
#include <QThread>

class CoreClient final : public QObject {
    Q_OBJECT
public:
    ~CoreClient() override;
    void runBackup(QString sourceRoot, QString archivePath, int policy);
    void runRestore(QString archivePath, QString destDir);
    void cancelCurrent();
    bool busy() const { return worker != nullptr; }

signals:
    void progress(int phase, int percent, QString path);
    void taskFinished(int code, QString message, QString archive);

private:
    void start(bool backup, QString first, QString second, int policy);
    static void onProgress(const bm_progress* info, void* context);
    bm_cancel_t token{};
    QThread* worker{};
};
