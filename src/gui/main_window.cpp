#include "main_window.h"
#include <QCloseEvent>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <functional>

namespace {

enum class Selection { DIRECTORY, OPEN, SAVE };

QLineEdit* pathField(QFormLayout* form, QString label, QString hint, QString id, Selection mode) {
    auto row = new QHBoxLayout;
    auto field = new QLineEdit;
    field->setPlaceholderText(hint);
    field->setObjectName(id);
    field->setClearButtonEnabled(true);
    auto browse = new QPushButton("浏览…");
    row->addWidget(field);
    row->addWidget(browse);
    form->addRow(label, row);
    QObject::connect(browse, &QPushButton::clicked, field, [=] {
        QString path;
        const QString filter = "备份归档 (*.bkm)";
        if (mode == Selection::DIRECTORY) {
            path = QFileDialog::getExistingDirectory(field, label, field->text());
        } else if (mode == Selection::SAVE) {
            path = QFileDialog::getSaveFileName(field, label, field->text(), filter, nullptr,
                                                 QFileDialog::DontConfirmOverwrite);
            if (!path.isEmpty() && !path.endsWith(".bkm", Qt::CaseInsensitive)) path += ".bkm";
        } else {
            path = QFileDialog::getOpenFileName(field, label, field->text(), filter);
        }
        if (!path.isEmpty()) field->setText(QDir::toNativeSeparators(path));
    });
    return field;
}

class OperationPage : public QWidget {
public:
    OperationPage(QString title, QString subtitle, QString action) {
        auto layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(14);
        auto heading = new QLabel(title);
        heading->setObjectName("heading");
        layout->addWidget(heading);
        layout->addWidget(new QLabel(subtitle));
        form = new QFormLayout;
        form->setVerticalSpacing(14);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        layout->addLayout(form);
        start = new QPushButton(action);
        start->setProperty("primary", true);
        start->setEnabled(false);
        layout->addWidget(start, 0, Qt::AlignRight);
        layout->addStretch();
    }

protected:
    void requirePaths(QLineEdit* a, QLineEdit* b) {
        auto update = [=] {
            start->setEnabled(!a->text().trimmed().isEmpty() && !b->text().trimmed().isEmpty());
        };
        connect(a, &QLineEdit::textChanged, this, update);
        connect(b, &QLineEdit::textChanged, this, update);
    }
    QFormLayout* form;
    QPushButton* start;
};

class BackupPage final : public OperationPage {
public:
    explicit BackupPage(std::function<void(QString, QString, int)> startBackup)
        : OperationPage("创建备份", "将普通文件和空目录保存到一个 .bkm 归档。", "开始备份") {
        auto source = pathField(form, "源目录", "选择待备份的文件夹", "source", Selection::DIRECTORY);
        auto archive = pathField(form, "保存到", "选择源目录外的归档文件", "output", Selection::SAVE);
        auto policy = new QComboBox;
        policy->addItems({"生成唯一文件名", "覆盖已有归档", "遇到同名文件时报错"});
        form->addRow("同名文件", policy);
        start->setObjectName("backup");
        requirePaths(source, archive);
        connect(start, &QPushButton::clicked, this, [=] {
            if (policy->currentIndex() == BM_OVERWRITE_REPLACE &&
                QMessageBox::question(this, "确认覆盖", "若归档已存在，将替换原文件。是否继续？\n" +
                    archive->text(), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
            startBackup(source->text(), archive->text(), policy->currentIndex());
        });
    }
};

class RestorePage final : public OperationPage {
public:
    explicit RestorePage(std::function<void(QString, QString)> startRestore)
        : OperationPage("还原备份", "先校验整个归档，再将文件写入新目录或空目录。", "开始还原") {
        archive = pathField(form, "归档文件", "选择 .bkm 文件", "input", Selection::OPEN);
        auto dest = pathField(form, "目标目录", "选择空目录，或输入新目录路径", "dest", Selection::DIRECTORY);
        start->setObjectName("restore");
        requirePaths(archive, dest);
        connect(start, &QPushButton::clicked, this, [=] { startRestore(archive->text(), dest->text()); });
    }
    QLineEdit* archive;
};

class TaskProgressDialog final : public QWidget {
public:
    explicit TaskProgressDialog(CoreClient& client) {
        auto layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        auto row = new QHBoxLayout;
        label = new QLabel("等待开始");
        label->setTextFormat(Qt::PlainText);
        label->setMinimumWidth(0);
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        cancel = new QPushButton("取消任务");
        cancel->setObjectName("cancel");
        cancel->setEnabled(false);
        row->addWidget(label, 1);
        row->addWidget(cancel);
        layout->addLayout(row);
        bar = new QProgressBar;
        bar->setValue(0);
        layout->addWidget(bar);
        details = new QPlainTextEdit;
        details->setReadOnly(true);
        details->setObjectName("result");
        details->setMaximumHeight(110);
        layout->addWidget(details);
        connect(cancel, &QPushButton::clicked, this, [this, &client] {
            cancel->setEnabled(false);
            label->setText("正在取消，请等待清理完成…");
            client.cancelCurrent();
        });
        connect(&client, &CoreClient::progress, this, &TaskProgressDialog::updateProgress, Qt::QueuedConnection);
    }

    void begin() {
        details->clear();
        cancel->setEnabled(true);
        updateProgress(0, -1, {});
    }

    void updateProgress(int phase, int percent, QString path) {
        static const QStringList stages{"校验参数", "扫描目录", "写入归档", "还原文件", "校验归档", "清理"};
        if (cancel->isEnabled()) label->setText(stages.value(phase) + "   " + path);
        bar->setRange(0, percent < 0 ? 0 : 100);
        if (percent >= 0) bar->setValue(percent);
    }

    void finish(int code, QString message) {
        cancel->setEnabled(false);
        label->setText(!code ? "已完成" : code == BM_ERR_CANCELLED ? "已取消" : "任务失败");
        bar->setRange(0, 100);
        bar->setValue(code ? 0 : 100);
        details->setPlainText(message);
    }

private:
    QLabel* label;
    QPushButton* cancel;
    QProgressBar* bar;
    QPlainTextEdit* details;
};

} // namespace

MainWindow::MainWindow() {
    setWindowTitle("BackupMaster 数据备份与还原");
    resize(820, 550);
    setMinimumSize(720, 510);
    auto root = new QWidget;
    setCentralWidget(root);
    auto layout = new QHBoxLayout(root);
    layout->setSpacing(0);
    layout->setContentsMargins(0, 0, 0, 0);
    auto nav = new QListWidget;
    nav->setFixedWidth(150);
    nav->addItems({"创建备份", "还原备份"});
    auto content = new QVBoxLayout;
    content->setContentsMargins(30, 26, 30, 24);
    auto pages = new QStackedWidget;
    auto status = new TaskProgressDialog(client);
    layout->addWidget(nav);
    layout->addLayout(content);
    content->addWidget(pages, 1);
    content->addWidget(status);
    auto begin = [=] {
        pages->setEnabled(false);
        nav->setEnabled(false);
        status->begin();
    };
    auto backup = new BackupPage([=](QString source, QString target, int policy) {
        begin();
        client.runBackup(source, target, policy);
    });
    auto restore = new RestorePage([=](QString archive, QString dest) {
        begin();
        client.runRestore(archive, dest);
    });
    pages->addWidget(backup);
    pages->addWidget(restore);
    connect(nav, &QListWidget::currentRowChanged, pages, &QStackedWidget::setCurrentIndex);
    nav->setCurrentRow(0);
    connect(&client, &CoreClient::taskFinished, this, [=](int code, QString message, QString path) {
        status->finish(code, message);
        pages->setEnabled(true);
        nav->setEnabled(true);
        if (!path.isEmpty()) restore->archive->setText(path);
        if (exiting) close();
    });
    setStyleSheet(R"(
        QWidget { font: 14px "Microsoft YaHei UI"; color: #203452; background: #f6f8fc; }
        QLabel#heading { font-size: 24px; font-weight: bold; }
        QListWidget { border: none; background: #142943; padding: 26px 10px; color: #deebff; }
        QListWidget::item { padding: 13px; margin-bottom: 6px; border-radius: 6px; }
        QListWidget::item:selected { background: #275cca; color: white; }
        QLineEdit, QComboBox, QPlainTextEdit, QPushButton {
            background: white; border: 1px solid #ccd6e3; border-radius: 6px; padding: 8px;
        }
        QPushButton { padding: 8px 16px; }
        QPushButton:hover { border-color: #275cca; }
        QPushButton[primary="true"] { background: #2055be; border: none; color: white; padding: 11px 26px; }
        QPushButton:disabled, QPushButton[primary="true"]:disabled { background: #e3eaf3; color: #637693; }
        QProgressBar { background: #e3eaf3; text-align: center; border: none; border-radius: 4px; }
        QProgressBar::chunk { background: #80d7c5; border-radius: 4px; }
    )");
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (!exiting && QMessageBox::question(this, "退出 BackupMaster",
            client.busy() ? "取消当前任务并在清理完成后退出？" : "确认退出？",
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        event->ignore();
        return;
    }
    exiting = true;
    if (client.busy()) {
        client.cancelCurrent();
        event->ignore();
    } else {
        event->accept();
    }
}
