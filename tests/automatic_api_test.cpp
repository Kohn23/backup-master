#include "file_fixture.h"
#include <backup/core.h>
#include <QProcess>

namespace bm::test {

TEST_F(FileFixture, AutomaticApiLifecycle) {
    // 即使整个 GoogleTest 程序一次运行，子进程也会在第一次调用 DLL 前隔离配置。
    if (!qEnvironmentVariableIsSet("BM_API_TEST_CHILD")) {
        wchar_t exe[32768]{};
        ASSERT_TRUE(GetModuleFileNameW(nullptr, exe, DWORD(std::size(exe))));
        QProcess child;
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("BM_API_TEST_CHILD", "1");
        env.insert("LOCALAPPDATA", QString::fromStdString(root));
        child.setProcessEnvironment(env);
        child.start(QString::fromWCharArray(exe), {"--gtest_filter=FileFixture.AutomaticApiLifecycle"});
        ASSERT_TRUE(child.waitForFinished(20000));
        ASSERT_EQ(child.exitCode(), 0) << child.readAllStandardOutput().constData();
        return;
    }
    wchar_t previous[32768]{};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", previous, DWORD(std::size(previous)));
    struct Cleanup {
        const wchar_t* previous;
        uint64_t session{};
        ~Cleanup() {
            if (session) bm_realtime_stop(session, nullptr);
            bm_scheduler_stop(nullptr);
            SetEnvironmentVariableW(L"LOCALAPPDATA", previous);
        }
    } cleanup{n ? previous : nullptr};
    ASSERT_TRUE(SetEnvironmentVariableW(L"LOCALAPPDATA", std::filesystem::u8path(root).c_str()));
    auto src = root + "/src", out = root + "/out";
    fs.createDirectory(src);
    fs.createDirectory(out);
    bm_schedule_config config{};
    config.struct_size = sizeof(config);
    config.name = "任务";
    config.source_root = src.c_str();
    config.archive_dir = out.c_str();
    config.prefix = "test";
    config.interval_seconds = 3600;
    config.encrypted = 1;
    bm_filter filter{"name", "*.txt"};
    config.filters = &filter;
    config.filter_count = 1;
    bm_error error{};
    char id[37]{};
    uint64_t revision{};
    ASSERT_EQ(bm_schedule_create(&config, 0, id, &revision, &error), BM_OK) << error.message;
    ASSERT_EQ(bm_scheduler_start(&error), BM_OK);
    ASSERT_EQ(bm_schedule_set_secret(id, "secret", &error), BM_OK);
    bm_schedule_list_result* list{};
    ASSERT_EQ(bm_schedule_list(&list, &error), BM_OK);
    ASSERT_EQ(list->count, 1u);
    EXPECT_STREQ(list->items[0].task_id, id);
    EXPECT_STREQ(list->items[0].filters[0].value, "*.txt");
    EXPECT_EQ(bm_schedule_update(list->items, revision, &revision, &error), BM_OK);
    bm_free(list);
    EXPECT_EQ(bm_schedule_remove(id, 1, &revision, &error), BM_ERR_CONFLICT);
    ASSERT_EQ(bm_schedule_remove(id, revision, &revision, &error), BM_OK);
    ASSERT_EQ(bm_scheduler_stop(&error), BM_OK);
    config.encrypted = 0;
    ASSERT_EQ(bm_realtime_start(&config, nullptr, nullptr, nullptr, &cleanup.session, &error), BM_OK);
    put(src + "/test.txt", "data");
    for (int i = 0; i < 100 && fs.enumerate(out).empty(); ++i) Sleep(50);
    EXPECT_EQ(bm_realtime_stop(cleanup.session, &error), BM_OK);
    cleanup.session = 0;
    bm_execution_list* logs{};
    ASSERT_EQ(bm_execution_log_recent(10, &logs, &error), BM_OK);
    ASSERT_EQ(logs->count, 1u);
    EXPECT_EQ(logs->items[0].code, BM_OK);
    EXPECT_TRUE(fs.exists(logs->items[0].archive));
    bm_free(logs);
}

} // namespace bm::test
