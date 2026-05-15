#include <QApplication>
#include <QSharedMemory>  // альтернатива мьютексу, кроссплатформенно

#include <windows.h>      // для именованного мьютекса

#include "mainwindow.h"
#include "traymanager.h"
#include "TaskbarCreatedFilter.h"

int main(int argc, char *argv[])
{
    // Пункт 10 — проверка повторного запуска через именованный мьютекс
    // Имя мьютекса уникально для приложения и пользователя
    HANDLE mutex = CreateMutexW(
        nullptr,
        TRUE,                        // сразу захватываем
        L"ClientZIVPO_SingleInstance_Mutex"
        );

    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        // Мьютекс уже существует — приложение уже запущено
        if (mutex) CloseHandle(mutex);
        return 0; // завершаемся до создания иконки в трее
    }

    QApplication app(argc, argv);

    // Чтобы приложение не завершалось когда закрывается последнее окно
    // (нужно для фонового режима — пункт 8)
    app.setQuitOnLastWindowClosed(false);

    MainWindow window;

    // Пункт 7 — если запущено с флагом --hidden, окно не показываем
    bool startHidden = app.arguments().contains("--hidden");
    if (!startHidden) {
        window.show();
    }

    TrayManager tray(&window);

    // Пункт 6 — фильтр системных событий Windows
    TaskbarCreatedFilter filter([&tray]() {
        tray.restoreTray();
    });
    app.installNativeEventFilter(&filter);

    int result = app.exec();

    // Освобождаем мьютекс при выходе
    ReleaseMutex(mutex);
    CloseHandle(mutex);

    return result;
}