#include <backup/core.h>
#include <QApplication>
#include <QLabel>
#include <QMainWindow>
#include <QTimer>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QMainWindow window;
    window.setWindowTitle("BackupMaster");
    auto* label = new QLabel(QStringLiteral("BackupMaster %1").arg(
        QString::fromUtf8(bm_version())), &window);
    label->setAlignment(Qt::AlignCenter);
    window.setCentralWidget(label);
    window.resize(640, 400);
    if (app.arguments().contains("--smoke-test")) {
        window.setAttribute(Qt::WA_DontShowOnScreen);
        QTimer::singleShot(0, &window, &QWidget::close);
    }
    window.show();
    return app.exec();
}
