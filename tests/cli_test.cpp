#include "file_fixture.h"
#include <QProcess>
#include <QCoreApplication>

namespace bm::test {

TEST_F(FileFixture, CliRoundTripAndExitCodes) {
    wchar_t exe[32768]{};
    ASSERT_TRUE(GetModuleFileNameW(nullptr, exe, DWORD(std::size(exe))));
    auto cli = std::filesystem::path(exe).parent_path() / "backup-master.exe";
    auto src = root + "/数据";
    fs.createDirectory(src);
    fs.createDirectory(src + "/空");
    put(src + "/a", std::string("a\0b", 3));
    QString base = QString::fromStdString(root);
    QString archive = base + "/包.bkm";
    auto run = [&](QStringList args, int expected) {
        QProcess process;
        process.start(QString::fromStdWString(cli.wstring()), args);
        ASSERT_TRUE(process.waitForFinished(10000));
        auto errors = process.readAllStandardError();
        EXPECT_EQ(process.exitCode(), expected) << errors.constData();
        if (!expected) {
            EXPECT_TRUE(errors.contains("100%"));
            EXPECT_TRUE(process.readAllStandardOutput().contains("成功"));
        } else {
            EXPECT_FALSE(errors.isEmpty());
        }
    };
    run({"backup"}, 2);
    run({"restore", "--archive", archive, "--dest", base + "/out"}, 1);
    run({"backup", "--source", base + "/数据", "--archive", archive}, 0);
    run({"backup", "--source", base + "/数据", "--archive", archive, "--overwrite", "fail"}, 1);
    run({"restore", "--archive", archive, "--dest", base + "/out"}, 0);
    EXPECT_EQ(get(root + "/out/a"), get(src + "/a"));
    EXPECT_EQ(fs.enumerate(root + "/out"), fs.enumerate(src));
}

} // namespace bm::test
