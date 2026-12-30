#pragma once

#include "core_client.h"
#include <QMainWindow>

class TrayController;

class MainWindow final : public QMainWindow {
public:
    explicit MainWindow(bool desktop = true);
    bool background();
    void requestExit();
    void endSession();
protected:
    void closeEvent(QCloseEvent* event) override;
private:
    CoreClient client;
    TrayController* tray{};
    bool exiting{}, explicitExit{};
};
