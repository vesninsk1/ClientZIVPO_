// traymanager.cpp
#include "traymanager.h"
#include "mainwindow.h"
#include "servicebridge.h"

#include <QSystemTrayIcon>
#include <QMenu>
#include <QApplication>
#include <QIcon>
#include <QDebug>
#include <QCoreApplication>

TrayManager::TrayManager(MainWindow *mainWindow, QObject *parent)
    : QObject(parent)
    , m_mainWindow(mainWindow)
{
    m_trayIcon = new QSystemTrayIcon(this);

    QIcon icon(":/icons/appIcon.png");
    qDebug() << "Tray icon is null:" << icon.isNull();
    m_trayIcon->setIcon(icon);
    m_trayIcon->setToolTip("ClientZIVPO");

    // Context menu (right-click)
    m_contextMenu = new QMenu();
    m_contextMenu->addAction("Открыть", this, &TrayManager::onOpen);
    m_contextMenu->addSeparator();
    // Requirement 4: "Выход" in tray menu → stop service
    m_contextMenu->addAction("Выход", this, &TrayManager::onExit);

    m_trayIcon->setContextMenu(m_contextMenu);

    connect(m_trayIcon, &QSystemTrayIcon::activated,
            this, &TrayManager::onActivated);

    m_trayIcon->show();
}

TrayManager::~TrayManager()
{
    delete m_contextMenu;
}

void TrayManager::restoreTray()
{
    m_trayIcon->hide();
    m_trayIcon->show();
}

void TrayManager::onActivated(QSystemTrayIcon::ActivationReason reason)
{
    if (reason == QSystemTrayIcon::Trigger)
        onOpen();
}
void TrayManager::onOpen()
{

    MainWindow *newWindow = new MainWindow();
    newWindow->show();
    newWindow->raise();
}
// Requirement 4: Tray "Выход" → send RPC stop request to service.
// Service shows Secure Desktop confirmation; if confirmed, service
// terminates all GUI apps (including us).
void TrayManager::onExit()
{
    ServiceBridge::RequestStop();
}
