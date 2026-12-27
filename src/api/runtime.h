#pragma once

#include "core/automation/realtime_backup_service.h"

namespace bm::api {

class CoreRuntime {
public:
    static CoreRuntime& instance() {
        static CoreRuntime runtime;
        return runtime;
    }
    TaskCoordinator tasks;
    ArchiveFactory archives;
    BackupService backups{tasks, archives};
    ExecutionLog records;
    BackupScheduler scheduler;
    RealtimeBackupService realtime;
private:
    CoreRuntime() : records(applicationDirectory()), scheduler(applicationDirectory(), backups, records),
                    realtime(backups, tasks, records) {}
};

} // namespace bm::api
