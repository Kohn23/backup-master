#pragma once

#include "backup_fields.h"
#include <array>
#include <QRegularExpressionValidator>

class ScheduleEditDialog final : public QDialog {
public:
    ScheduleEditDialog(QWidget* parent, const bm_schedule_config* task, uint64_t revision) : QDialog(parent) {
        setWindowTitle(task ? "编辑任务" : "新建定时备份");
        resize(640, 570);
        auto layout = new QVBoxLayout(this);
        auto scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto body = new QWidget;
        auto form = new QFormLayout(body);
        scroll->setWidget(body);
        layout->addWidget(scroll);

        auto name = new QLineEdit;
        name->setObjectName("scheduleName");
        form->addRow("任务名称", name);
        auto source = pathField(form, "备份源", "选择文件或文件夹", "scheduleRoot", Selection::SOURCE);
        auto directory = pathField(form, "归档目录", "选择归档保存位置", "scheduleDir", Selection::DIRECTORY);
        auto first = new QDateTimeEdit;
        first->setCalendarPopup(true);
        first->setDisplayFormat("yyyy-MM-dd HH:mm:ss");
        first->setDateTime(task ? QDateTime::fromSecsSinceEpoch(task->first_run) : QDateTime::currentDateTime().addSecs(3600));
        form->addRow("首次执行", first);
        auto period = new QHBoxLayout;
        auto value = new QLineEdit;
        value->setValidator(new QRegularExpressionValidator(QRegularExpression("[1-9][0-9]{0,9}"), value));
        auto unit = new QComboBox;
        unit->addItems({"秒", "分钟", "小时", "天", "周"});
        const std::array<uint32_t, 5> scale{1, 60, 3600, 86400, 604800};
        auto seconds = task ? task->interval_seconds : 3600u;
        int index = 4;
        while (seconds % scale[index]) --index;
        unit->setCurrentIndex(index);
        value->setText(QString::number(seconds / scale[index]));
        period->addWidget(value);
        period->addWidget(unit);
        form->addRow("每隔", period);
        auto enabled = new QCheckBox("创建后启动");
        enabled->setChecked(!task || task->enabled);
        if (!task) form->addRow(enabled);

        auto retention = new QHBoxLayout;
        auto limit = [&](QString text, uint32_t n) {
            auto check = new QCheckBox(text);
            auto spin = new QLineEdit(QString::number(n ? n : 7));
            spin->setValidator(new QRegularExpressionValidator(QRegularExpression("[1-9][0-9]{0,9}"), spin));
            check->setChecked(n != 0);
            spin->setEnabled(n != 0);
            connect(check, &QCheckBox::toggled, spin, &QLineEdit::setEnabled);
            retention->addWidget(check);
            retention->addWidget(spin);
            return spin;
        };
        auto count = limit("份数", task ? task->max_count : 0);
        auto days = limit("天数", task ? task->max_age_days : 0);
        form->addRow("保留上限", retention);
        form->addRow(new QLabel("成功后清理超过任一上限的旧归档，始终保留最新一份。"));
        auto toggle = new QCheckBox("高级设置");
        form->addRow(toggle);
        auto advanced = new QWidget;
        auto options = new QFormLayout(advanced);
        form->addRow(advanced);
        auto prefix = new QLineEdit;
        options->addRow("文件名前缀", prefix);
        auto compression = new QComboBox;
        compression->addItems({"无压缩", "RLE", "Huffman", "LZ77"});
        auto policy = new QComboBox;
        policy->addItems({"唯一命名", "覆盖", "冲突报错"});
        auto select = new QPushButton("筛选…");
        select->setObjectName("scheduleFilter");
        auto processing = new QHBoxLayout;
        for (auto box : {compression, policy}) processing->addWidget(box);
        processing->addWidget(select);
        options->addRow("处理选项", processing);
        auto filters = new FilterDialog(this);
        connect(select, &QPushButton::clicked, this, [filters] {
            TaskOptions old;
            filters->collect(old);
            if (filters->exec() != Accepted) filters->load(old.filters);
        });
        auto encrypted = new QCheckBox("加密归档");
        auto password = passwordBox("scheduleSecret", task && task->encrypted ? "留空沿用原密码" : "输入密码");
        auto confirm = passwordBox("scheduleConfirm", "再次输入密码");
        options->addRow(encrypted, password);
        options->addRow("确认密码", confirm);
        auto hint = new QLabel("密码由当前 Windows 用户保护。更换密码后，旧归档仍需原密码。");
        hint->setWordWrap(true);
        options->addRow(hint);
        auto security = [=](bool on) {
            for (auto edit : {password, confirm}) {
                edit->clear();
                edit->setEnabled(on);
            }
        };
        security(false);
        connect(encrypted, &QCheckBox::toggled, this, security);
        connect(toggle, &QCheckBox::toggled, advanced, &QWidget::setVisible);
        advanced->hide();
        connect(source, &QLineEdit::textChanged, this, [=](QString path) {
            QFileInfo info(path);
            select->setEnabled(!info.isFile());
            if (!task && !name->isModified()) name->setText(info.fileName());
            if (!task && !prefix->isModified()) prefix->setText(info.fileName());
        });
        if (task) {
            source->setText(QString::fromUtf8(task->source_root));
            directory->setText(QString::fromUtf8(task->archive_dir));
            name->setText(QString::fromUtf8(task->name));
            prefix->setText(QString::fromUtf8(task->prefix));
            compression->setCurrentIndex(task->compression);
            policy->setCurrentIndex(task->overwrite);
            encrypted->setChecked(task->encrypted);
            TaskOptions old;
            for (uint32_t i = 0; i < task->filter_count; ++i)
                old.filters.emplace_back(task->filters[i].key, task->filters[i].value);
            filters->load(old.filters);
            toggle->setChecked(task->credential_error);
        }

        auto message = new QLabel;
        message->setWordWrap(true);
        layout->addWidget(message);
        auto buttons = new QDialogButtonBox;
        auto save = buttons->addButton("保存任务", QDialogButtonBox::AcceptRole);
        save->setObjectName("scheduleSave");
        save->setProperty("primary", true);
        connect(buttons->addButton("取消", QDialogButtonBox::RejectRole), &QPushButton::clicked, this, &QDialog::reject);
        layout->addWidget(buttons);
        connect(save, &QPushButton::clicked, this, [=] {
            auto duration = value->text().toULongLong() * scale[unit->currentIndex()];
            auto valid = [](QLineEdit* field) { return !field->isEnabled() || field->text().toUInt() > 0; };
            if (!duration || duration > UINT32_MAX || !valid(count) || !valid(days))
                return message->setText("周期秒数和保留上限须介于 1 和 4294967295 之间。");
            if (encrypted->isChecked() && (password->text() != confirm->text() ||
                ((!task || !task->encrypted || task->credential_error) && password->text().isEmpty()))) {
                toggle->setChecked(true);
                return message->setText("请填写并确认加密密码。");
            }
            if (policy->currentIndex() == BM_OVERWRITE_REPLACE &&
                QMessageBox::question(this, "覆盖确认", "允许替换同名归档？") != QMessageBox::Yes) return;
            AutomationInput input;
            if (task) input.id = task->task_id;
            input.source = source->text().toUtf8();
            input.directory = directory->text().toUtf8();
            input.prefix = prefix->text().toUtf8();
            input.name = name->text().trimmed().toUtf8();
            input.options.password = password->text().toUtf8();
            if (select->isEnabled()) filters->collect(input.options);
            input.bind();
            auto& c = input.config;
            c.enabled = enabled->isChecked();
            c.encrypted = encrypted->isChecked();
            c.password = input.options.password.constData();
            c.compression = compression->currentIndex();
            c.overwrite = policy->currentIndex();
            c.first_run = first->dateTime().toSecsSinceEpoch();
            c.interval_seconds = uint32_t(duration);
            c.max_count = count->isEnabled() ? count->text().toUInt() : 0;
            c.max_age_days = days->isEnabled() ? days->text().toUInt() : 0;
            bm_error error{};
            char id[37]{};
            uint64_t updated{};
            int code = task ? bm_schedule_update(&c, revision, &updated, &error)
                            : bm_schedule_create(&c, revision, id, &updated, &error);
            if (code) return message->setText(QString::fromUtf8(error.message));
            password->clear();
            confirm->clear();
            accept();
        });
    }
};
