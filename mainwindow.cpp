#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QCloseEvent>
#include <QApplication>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    setWindowTitle("ClientZIVPO");

    // Пункт 9 — меню "Файл" → "Выход"
    QMenu *fileMenu = menuBar()->addMenu("Файл");
    fileMenu->addAction("Выход", qApp, &QApplication::quit);
}

MainWindow::~MainWindow()
{
    delete ui;
}

// Пункт 8 — при закрытии окна просто скрываем его,
// приложение продолжает работать в фоне
void MainWindow::closeEvent(QCloseEvent *event)
{
    event->ignore();  // не закрываем по-настоящему
    hide();           // просто прячем окно
}