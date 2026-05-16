// mainwindow.cpp
#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "servicebridge.h"

#include <QCloseEvent>
#include <QApplication>
#include <QMessageBox>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    setWindowTitle("ClientZIVPO");

    // Requirement 3: "Файл" -> "Выход" stops the service
    QMenu *fileMenu = menuBar()->addMenu("Файл");
    fileMenu->addAction("Выход", this, &MainWindow::onMenuExit);
}

MainWindow::~MainWindow()
{
    delete ui;
}

// Requirement 3: Stop service via RPC when "Выход" is selected from menu
void MainWindow::onMenuExit()
{
    // The service will show confirmation on Secure Desktop.
    // If confirmed, service stops and we will be terminated by it.
    // If not, nothing happens.
    ServiceBridge::RequestStop();
}

// Closing the window just hides it - app stays in tray
void MainWindow::closeEvent(QCloseEvent *event)
{
    event->ignore();
    hide();
}
