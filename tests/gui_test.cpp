#include "file_fixture.h"
#include "gui/main_window.h"
#include <QApplication>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QElapsedTimer>

namespace bm::test {

TEST_F(FileFixture, GuiRoundTripProgressAndCancel) {
    int argc = 1;
    char name[] = "gui-test";
    char* argv[]{name, nullptr};
    QApplication app(argc, argv);
    MainWindow window;
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.show();
    auto field = [&](const char* id) { return window.findChild<QLineEdit*>(id); };
    auto button = [&](const char* id) { return window.findChild<QPushButton*>(id); };
    auto result = window.findChild<QPlainTextEdit*>("result");
    auto nav = window.findChild<QListWidget*>();
    auto wait = [&] {
        QElapsedTimer timer;
        timer.start();
        while (!nav->isEnabled() && timer.elapsed() < 8000) {
            app.processEvents();
            Sleep(1);
        }
        return nav->isEnabled();
    };
    auto src = root + "/源";
    fs.createDirectory(src);
    fs.createDirectory(src + "/空");
    put(src + "/data", std::string(160000, 'x') + std::string("\0y", 2));
    auto base = QString::fromStdString(root);
    EXPECT_FALSE(button("backup")->isEnabled());
    field("source")->setText(base + "/源");
    field("output")->setText(base + "/a.bkm");
    button("backup")->click();
    EXPECT_FALSE(nav->isEnabled());
    ASSERT_TRUE(wait());
    ASSERT_TRUE(result->toPlainText().contains("备份成功")) << result->toPlainText().toStdString();
    EXPECT_EQ(window.findChild<QProgressBar*>()->value(), 100);
    nav->setCurrentRow(1);
    EXPECT_FALSE(field("input")->text().isEmpty());
    field("dest")->setText(base + "/目标");
    button("restore")->click();
    ASSERT_TRUE(wait());
    ASSERT_TRUE(result->toPlainText().contains("还原成功")) << result->toPlainText().toStdString();
    EXPECT_EQ(fs.enumerate(root + "/目标"), fs.enumerate(src));
    EXPECT_EQ(get(root + "/目标/data"), get(src + "/data"));
    button("restore")->click();
    ASSERT_TRUE(wait());
    EXPECT_TRUE(result->toPlainText().contains("空目录"));
    nav->setCurrentRow(0);
    field("output")->setText(base + "/cancel.bkm");
    button("backup")->click();
    button("cancel")->click();
    ASSERT_TRUE(wait());
    EXPECT_TRUE(result->toPlainText().contains("取消"));
    EXPECT_FALSE(fs.exists(root + "/cancel.bkm"));
}

} // namespace bm::test
