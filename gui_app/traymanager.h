#pragma once
// traymanager.h
#include <windows.h>
#include <QObject>
#include <QSystemTrayIcon>

class QMenu;
class MainWindow;

class TrayManager : public QObject
{
    Q_OBJECT

public:
    explicit TrayManager(MainWindow *mainWindow, QObject *parent = nullptr);
    ~TrayManager();

    void restoreTray();

private slots:
    void onActivated(QSystemTrayIcon::ActivationReason reason);
    void onOpen();
    // Requirement 4: "Выход" in tray context menu → stop service
    void onExit();


private:
    MainWindow        *m_mainWindow = nullptr;
    QSystemTrayIcon   *m_trayIcon   = nullptr;
    QMenu             *m_contextMenu = nullptr;
};
