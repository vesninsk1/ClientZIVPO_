#include "traymanager.h"
#include "mainwindow.h"
#include <QDebug>
#include <QSystemTrayIcon>
#include <QMenu>
#include <QApplication>
#include <QIcon>
#include <QStyle>
#include <QPainter>
#include <QFont>
#include <QColor>

TrayManager::TrayManager(MainWindow *mainWindow, QObject *parent)
    : QObject(parent)
    , m_mainWindow(mainWindow)
{
    m_trayIcon = new QSystemTrayIcon(this);

    // Иконка из ресурсов (prefix="/icons", файл appIcon.png)
    QIcon icon("C:/ClientZIVPO/appIcon.png");
    qDebug() << "Icon is null:" << icon.isNull();
    m_trayIcon->setIcon(icon);
    m_trayIcon->setToolTip("ClientZIVPO");

    // Контекстное меню (правая кнопка) — пункты 3, 4, 5
    m_contextMenu = new QMenu();
    m_contextMenu->addAction("Открыть", this, &TrayManager::onOpen);
    m_contextMenu->addSeparator();
    m_contextMenu->addAction("Выход",   this, &TrayManager::onExit);

    m_trayIcon->setContextMenu(m_contextMenu);

    // Левая кнопка мыши — пункт 2
    connect(m_trayIcon, &QSystemTrayIcon::activated,
            this, &TrayManager::onActivated);

    m_trayIcon->show(); // пункт 1
}

TrayManager::~TrayManager()
{
    delete m_contextMenu;
}

// Пункт 6 — пересоздаём иконку после перезапуска Explorer
void TrayManager::restoreTray()
{
    m_trayIcon->hide();
    m_trayIcon->show();
}

void TrayManager::onActivated(QSystemTrayIcon::ActivationReason reason)
{
    // Левая кнопка мыши
    if (reason == QSystemTrayIcon::Trigger) {
        onOpen();
    }
}

void TrayManager::onOpen()
{
    if (m_mainWindow) {
        m_mainWindow->show();
        m_mainWindow->raise();
        m_mainWindow->activateWindow();
    }
}

void TrayManager::onExit()
{
    qApp->quit();
}