#include "main_window.h"
#include <QApplication>
#include <QTimer>
#include <QSessionManager>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    MainWindow window(!app.arguments().contains("--smoke-test"));
    QObject::connect(&app, &QGuiApplication::commitDataRequest, &window,
        [&window](QSessionManager&) { window.endSession(); }, Qt::DirectConnection);
    if (app.arguments().contains("--smoke-test")) {
        window.setAttribute(Qt::WA_DontShowOnScreen);
        QTimer::singleShot(0, &app, &QApplication::quit);
    }
    if (!app.arguments().contains("--background") || !window.background()) window.show();
    return app.exec();
}
