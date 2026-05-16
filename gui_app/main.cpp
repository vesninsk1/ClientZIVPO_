// main.cpp - ClientZIVPO GUI Application
// Задание 2: интеграция со службой Windows
#include <QApplication>
#include <windows.h>
#include <winsvc.h>
#include <tlhelp32.h>
#include <rpc.h>

#include "mainwindow.h"
#include "traymanager.h"
#include "TaskbarCreatedFilter.h"
#include "servicebridge.h"   // RPC client + service utilities

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "rpcrt4.lib")

// ============================================================
// Check whether our parent process is the Windows service.
// We compare the parent PID's image name against the service exe.
// ============================================================
static bool IsParentTheService()
{
    DWORD parentPid = 0;
    DWORD myPid = GetCurrentProcessId();

    HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnap == INVALID_HANDLE_VALUE) return false;

    PROCESSENTRY32W pe = {};
    pe.dwSize = sizeof(pe);

    if (Process32FirstW(hSnap, &pe))
    {
        do {
            if (pe.th32ProcessID == myPid)
            {
                parentPid = pe.th32ParentProcessID;
                break;
            }
        } while (Process32NextW(hSnap, &pe));
    }

    // Now find parent's image name
    bool found = false;
    if (parentPid != 0 && Process32FirstW(hSnap, &pe))
    {
        do {
            if (pe.th32ProcessID == parentPid)
            {
                // Check if executable name matches service binary
                std::wstring name = pe.szExeFile;
                // Convert to lowercase for comparison
                for (auto& c : name) c = towlower(c);
                found = (name == L"clientzivposervice.exe");
                break;
            }
        } while (Process32NextW(hSnap, &pe));
    }

    CloseHandle(hSnap);
    return found;
}

// ============================================================
// Check service state
// ============================================================
static DWORD GetServiceState()
{
    SC_HANDLE hSCM = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!hSCM) return SERVICE_STOPPED;

    SC_HANDLE hSvc = OpenServiceW(hSCM, L"ClientZIVPOService",
                                  SERVICE_QUERY_STATUS);
    if (!hSvc)
    {
        CloseServiceHandle(hSCM);
        return SERVICE_STOPPED;
    }

    SERVICE_STATUS ss = {};
    QueryServiceStatus(hSvc, &ss);
    CloseServiceHandle(hSvc);
    CloseServiceHandle(hSCM);
    return ss.dwCurrentState;
}

// ============================================================
// Start the service and wait for Running state
// ============================================================
static bool StartAndWaitService()
{
    SC_HANDLE hSCM = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!hSCM) return false;

    SC_HANDLE hSvc = OpenServiceW(hSCM, L"ClientZIVPOService",
                                  SERVICE_START | SERVICE_QUERY_STATUS);
    if (!hSvc)
    {
        CloseServiceHandle(hSCM);
        return false;
    }

    StartServiceW(hSvc, 0, nullptr);  // ignore error if already started

    // Poll until Running or timeout (10 seconds)
    for (int i = 0; i < 100; ++i)
    {
        SERVICE_STATUS ss = {};
        QueryServiceStatus(hSvc, &ss);
        if (ss.dwCurrentState == SERVICE_RUNNING)
        {
            CloseServiceHandle(hSvc);
            CloseServiceHandle(hSCM);
            return true;
        }
        Sleep(100);
    }

    CloseServiceHandle(hSvc);
    CloseServiceHandle(hSCM);
    return false;
}

// ============================================================
// main
// ============================================================
int main(int argc, char *argv[])
{
    // ---------------------------------------------------------
    // Requirement 1: Check if service is running.
    // If not - start it and wait, then exit.
    // ---------------------------------------------------------
    bool launchedByService = false;
    for (int i = 1; i < argc; ++i)
    {
        if (strcmp(argv[i], "--service-child") == 0)
        {
            launchedByService = true;
            break;
        }
    }

    if (!launchedByService)
    {
        DWORD state = GetServiceState();
        if (state != SERVICE_RUNNING)
        {
            // Try to start service (requires elevated privileges)
            StartAndWaitService();
        }
        // Whether we started it or not, exit - service will relaunch us
        return 0;
    }

    // ---------------------------------------------------------
    // Requirement 2: Verify parent process is the service.
    // ---------------------------------------------------------
    if (!IsParentTheService())
    {
        return 0; // not launched by service - exit silently
    }

    // ---------------------------------------------------------
    // Single-instance mutex per user session
    // ---------------------------------------------------------
    HANDLE mutex = CreateMutexW(nullptr, TRUE,
                                L"ClientZIVPO_SingleInstance_Mutex");
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        if (mutex) CloseHandle(mutex);
        return 0;
    }

    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);

    // Main window starts hidden (service passed --service-child)
    MainWindow window;
    // Window is hidden by default when launched by service

    TrayManager tray(&window);

    TaskbarCreatedFilter filter([&tray]() {
        tray.restoreTray();
    });
    app.installNativeEventFilter(&filter);

    int result = app.exec();

    ReleaseMutex(mutex);
    CloseHandle(mutex);
    return result;
}
