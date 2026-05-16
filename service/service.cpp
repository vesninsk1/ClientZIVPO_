#include <windows.h>
#include <wtsapi32.h>
#include <userenv.h>
#include <sddl.h>
#include <aclapi.h>
#include <winsvc.h>
#include <tlhelp32.h>
#include <rpc.h>
#include <rpcndr.h>
#include <stdio.h>
#include <map>
#include <mutex>
#include <vector>
#include <string>
#include <thread>
#include <atomic>

#pragma comment(lib, "wtsapi32.lib")
#pragma comment(lib, "userenv.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "rpcrt4.lib")

static SERVICE_STATUS          g_ServiceStatus    = {};
static SERVICE_STATUS_HANDLE   g_StatusHandle     = nullptr;
static HANDLE                  g_StopEvent        = nullptr;
static std::atomic<bool>       g_Stopping         = {};

static std::map<DWORD, HANDLE> g_GUIProcesses;
static std::mutex              g_GUIProcessMutex;

static const wchar_t* SERVICE_NAME = L"ClientZIVPOService";
static wchar_t GUI_APP_PATH[MAX_PATH] = {0};

// Forward declarations
void WINAPI ServiceMain(DWORD argc, LPWSTR* argv);
void WINAPI ServiceCtrlHandler(DWORD ctrl);
DWORD WINAPI ServiceWorkerThread(LPVOID param);
bool LaunchGUIInSession(DWORD sessionId);
void KillAllGUIApps();
bool SetProtectedDACL(HANDLE hProcess);
void StartRPCServer();
void StopRPCServer();
std::vector<DWORD> GetActiveSessions();
static void InitGuiPath();
void LogEvent(const wchar_t* message);

// ============================================================
// Log to Windows Event Log
// ============================================================
void LogEvent(const wchar_t* message)
{
    HANDLE hEventLog = RegisterEventSourceW(nullptr, SERVICE_NAME);
    if (hEventLog)
    {
        ReportEventW(hEventLog, EVENTLOG_INFORMATION_TYPE, 0, 0, nullptr, 1, 0, &message, nullptr);
        DeregisterEventSource(hEventLog);
    }
}

// ============================================================
// Initialize GUI path from service location
// ============================================================
static void InitGuiPath()
{
    if (GUI_APP_PATH[0] != 0) return;
    
    wchar_t servicePath[MAX_PATH];
    GetModuleFileNameW(nullptr, servicePath, MAX_PATH);
    
    wcscpy_s(GUI_APP_PATH, MAX_PATH, servicePath);
    wchar_t* lastSlash = wcsrchr(GUI_APP_PATH, L'\\');
    if (lastSlash)
    {
        wcscpy_s(lastSlash + 1, MAX_PATH - (lastSlash + 1 - GUI_APP_PATH), L"ClientZIVPO.exe");
    }
    
    LogEvent(L"=== InitGuiPath ===");
    LogEvent(servicePath);
    LogEvent(GUI_APP_PATH);
}

// ============================================================
// Set protected DACL on process
// ============================================================
bool SetProtectedDACL(HANDLE hProcess)
{
    LogEvent(L"SetProtectedDACL called");
    
    if (!hProcess || hProcess == INVALID_HANDLE_VALUE) {
        LogEvent(L"Invalid handle");
        return false;
    }
    
    HANDLE hToken = nullptr;
    OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken);
    
    DWORD sidSize = 0;
    GetTokenInformation(hToken, TokenUser, nullptr, 0, &sidSize);
    PTOKEN_USER pTokenUser = (PTOKEN_USER)malloc(sidSize);
    GetTokenInformation(hToken, TokenUser, pTokenUser, sidSize, &sidSize);
    
    PACL pDacl = nullptr;
    DWORD dwAclSize = sizeof(ACL) + 
                      sizeof(ACCESS_DENIED_ACE) * 2 + 
                      sizeof(ACCESS_ALLOWED_ACE) * 2 + 256;
    
    pDacl = (PACL)LocalAlloc(LPTR, dwAclSize);
    InitializeAcl(pDacl, dwAclSize, ACL_REVISION);
    
    SID_IDENTIFIER_AUTHORITY worldAuth = SECURITY_WORLD_SID_AUTHORITY;
    PSID pEveryoneSid = nullptr;
    AllocateAndInitializeSid(&worldAuth, 1, SECURITY_WORLD_RID, 0,0,0,0,0,0,0, &pEveryoneSid);
    
    SID_IDENTIFIER_AUTHORITY ntAuth = SECURITY_NT_AUTHORITY;
    PSID pAdminSid = nullptr;
    AllocateAndInitializeSid(&ntAuth, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0,0,0,0,0,0, &pAdminSid);
    
    PSID pSystemSid = nullptr;
    AllocateAndInitializeSid(&ntAuth, 1, SECURITY_LOCAL_SYSTEM_RID, 0,0,0,0,0,0,0, &pSystemSid);
    
    AddAccessDeniedAce(pDacl, ACL_REVISION, PROCESS_TERMINATE, pEveryoneSid);
    AddAccessDeniedAce(pDacl, ACL_REVISION, PROCESS_TERMINATE, pAdminSid);
    AddAccessAllowedAce(pDacl, ACL_REVISION, PROCESS_ALL_ACCESS, pSystemSid);
    
    DWORD dwRes = SetSecurityInfo(hProcess, SE_KERNEL_OBJECT,
                                  DACL_SECURITY_INFORMATION,
                                  nullptr, nullptr, pDacl, nullptr);
    
    wchar_t msg[256];
    wsprintfW(msg, L"SetSecurityInfo result: %d", dwRes);
    LogEvent(msg);
    
    FreeSid(pEveryoneSid);
    FreeSid(pAdminSid);
    FreeSid(pSystemSid);
    free(pTokenUser);
    CloseHandle(hToken);
    LocalFree(pDacl);
    
    return (dwRes == ERROR_SUCCESS);
}

// ============================================================
// Launch GUI in a specific session
// ============================================================
bool LaunchGUIInSession(DWORD sessionId)
{
    if (sessionId == 0) return false;
    
    HANDLE hToken = nullptr;
    if (!WTSQueryUserToken(sessionId, &hToken))
    {
        wchar_t msg[256];
        wsprintfW(msg, L"WTSQueryUserToken failed for session %d, error: %d", sessionId, GetLastError());
        LogEvent(msg);
        return false;
    }

    HANDLE hDupToken = nullptr;
    if (!DuplicateTokenEx(hToken, MAXIMUM_ALLOWED, nullptr,
                          SecurityImpersonation, TokenPrimary, &hDupToken))
    {
        CloseHandle(hToken);
        LogEvent(L"DuplicateTokenEx failed");
        return false;
    }
    CloseHandle(hToken);

    LPVOID pEnv = nullptr;
    CreateEnvironmentBlock(&pEnv, hDupToken, FALSE);

    STARTUPINFOW si = {};
    si.cb          = sizeof(si);
    si.dwFlags     = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.lpDesktop   = const_cast<wchar_t*>(L"winsta0\\default");

    wchar_t cmdLine[MAX_PATH + 64];
    swprintf(cmdLine, MAX_PATH + 63, L"\"%s\" --service-child", GUI_APP_PATH);

    PROCESS_INFORMATION pi = {};
    BOOL launched = CreateProcessAsUserW(
        hDupToken, GUI_APP_PATH, cmdLine,
        nullptr, nullptr, FALSE,
        CREATE_NEW_CONSOLE | CREATE_UNICODE_ENVIRONMENT | CREATE_NEW_PROCESS_GROUP,
        pEnv, nullptr, &si, &pi
        );

    if (pEnv) DestroyEnvironmentBlock(pEnv);
    CloseHandle(hDupToken);

    if (!launched)
    {
        wchar_t msg[256];
        wsprintfW(msg, L"CreateProcessAsUserW failed, error: %d", GetLastError());
        LogEvent(msg);
        return false;
    }

    SetProtectedDACL(pi.hProcess);

    {
        std::lock_guard<std::mutex> lock(g_GUIProcessMutex);
        auto it = g_GUIProcesses.find(sessionId);
        if (it != g_GUIProcesses.end())
        {
            TerminateProcess(it->second, 0);
            CloseHandle(it->second);
        }
        g_GUIProcesses[sessionId] = pi.hProcess;
    }

    CloseHandle(pi.hThread);
    
    wchar_t msg[256];
    wsprintfW(msg, L"GUI launched successfully in session %d", sessionId);
    LogEvent(msg);
    
    return true;
}

void KillAllGUIApps()
{
    std::lock_guard<std::mutex> lock(g_GUIProcessMutex);
    for (auto& kv : g_GUIProcesses)
    {
        TerminateProcess(kv.second, 0);
        CloseHandle(kv.second);
    }
    g_GUIProcesses.clear();
    LogEvent(L"All GUI applications terminated");
}

std::vector<DWORD> GetActiveSessions()
{
    std::vector<DWORD> sessions;
    WTS_SESSION_INFOW* pInfo = nullptr;
    DWORD count = 0;

    if (WTSEnumerateSessionsW(WTS_CURRENT_SERVER_HANDLE, 0, 1, &pInfo, &count))
    {
        for (DWORD i = 0; i < count; ++i)
        {
            if (pInfo[i].SessionId == 0) continue;
            if (pInfo[i].State != WTSDisconnected)
            {
                sessions.push_back(pInfo[i].SessionId);
            }
        }
        WTSFreeMemory(pInfo);
    }
    return sessions;
}

// ============================================================
// Window procedure for session notifications
// ============================================================
static HWND g_hwndNotify = nullptr;

static LRESULT CALLBACK NotifyWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_WTSSESSION_CHANGE)
    {
        DWORD sessionId = static_cast<DWORD>(lp);
        if (wp == WTS_SESSION_LOGON && sessionId != 0)
        {
            LaunchGUIInSession(sessionId);
        }
        else if (wp == WTS_SESSION_LOGOFF && sessionId != 0)
        {
            std::lock_guard<std::mutex> lock(g_GUIProcessMutex);
            auto it = g_GUIProcesses.find(sessionId);
            if (it != g_GUIProcesses.end())
            {
                CloseHandle(it->second);
                g_GUIProcesses.erase(it);
            }
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void CreateNotifyWindow()
{
    WNDCLASSEXW wc   = {};
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = NotifyWndProc;
    wc.hInstance     = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"ClientZIVPO_NotifyClass";
    RegisterClassExW(&wc);

    g_hwndNotify = CreateWindowExW(0, L"ClientZIVPO_NotifyClass",
                                   L"", WS_OVERLAPPED, 0, 0, 0, 0,
                                   HWND_MESSAGE, nullptr,
                                   GetModuleHandleW(nullptr), nullptr);
    if (g_hwndNotify)
        WTSRegisterSessionNotification(g_hwndNotify, NOTIFY_FOR_ALL_SESSIONS);
}

// ============================================================
// RPC Server
// ============================================================
extern "C" long StopService(handle_t, long requestingSessionId)
{
    // Остановка без подтверждения
    if (g_StopEvent)
        SetEvent(g_StopEvent);
    return 0;
}

typedef void (*RPC_DISPATCH_FUNCTION)(PRPC_MESSAGE);

static void StopService_Stub(PRPC_MESSAGE pMsg)
{
    long sessionId = 0;
    if (pMsg->BufferLength >= sizeof(long))
        memcpy(&sessionId, pMsg->Buffer, sizeof(long));

    long result = StopService(pMsg->Handle, sessionId);
    pMsg->BufferLength = sizeof(long);
    memcpy(pMsg->Buffer, &result, sizeof(long));
}

static RPC_DISPATCH_FUNCTION s_DispatchFunctions[] = { StopService_Stub };
static RPC_DISPATCH_TABLE s_DispatchTable = { 1, s_DispatchFunctions, 0 };
static RPC_SERVER_INTERFACE s_ServerInterface = {};
static bool g_RPCRunning = false;

static void InitServerInterface()
{
    s_ServerInterface.Length = sizeof(RPC_SERVER_INTERFACE);

    s_ServerInterface.InterfaceId.SyntaxGUID = {
        0x6BFFD098, 0xA112, 0x3610,
        {0x98, 0x33, 0x46, 0xC3, 0xF8, 0x7E, 0x34, 0x5A}
    };
    s_ServerInterface.InterfaceId.SyntaxVersion.MajorVersion = 1;
    s_ServerInterface.InterfaceId.SyntaxVersion.MinorVersion = 0;

    s_ServerInterface.TransferSyntax.SyntaxGUID = {
        0x8A885D04, 0x1CEB, 0x11C9,
        {0x9F, 0xE8, 0x08, 0x00, 0x2B, 0x10, 0x48, 0x60}
    };
    s_ServerInterface.TransferSyntax.SyntaxVersion.MajorVersion = 2;
    s_ServerInterface.TransferSyntax.SyntaxVersion.MinorVersion = 0;

    s_ServerInterface.DispatchTable = &s_DispatchTable;
}

void StartRPCServer()
{
    InitServerInterface();

    RPC_STATUS status;

    status = RpcServerUseProtseqEpW(
        reinterpret_cast<RPC_WSTR>(const_cast<wchar_t*>(L"ncalrpc")),
        RPC_C_PROTSEQ_MAX_REQS_DEFAULT,
        reinterpret_cast<RPC_WSTR>(const_cast<wchar_t*>(L"ClientZIVPOEndpoint")),
        nullptr
        );
    if (status != RPC_S_OK)
    {
        LogEvent(L"RpcServerUseProtseqEpW failed");
        return;
    }

    status = RpcServerRegisterIf2(
        reinterpret_cast<RPC_IF_HANDLE>(&s_ServerInterface),
        nullptr, nullptr,
        RPC_IF_ALLOW_LOCAL_ONLY,
        RPC_C_LISTEN_MAX_CALLS_DEFAULT,
        static_cast<UINT>(-1),
        nullptr
        );
    if (status != RPC_S_OK)
    {
        LogEvent(L"RpcServerRegisterIf2 failed");
        return;
    }

    status = RpcServerListen(1, RPC_C_LISTEN_MAX_CALLS_DEFAULT, TRUE);
    g_RPCRunning = (status == RPC_S_OK || status == RPC_S_ALREADY_LISTENING);
    
    if (g_RPCRunning)
        LogEvent(L"RPC Server started successfully");
    else
        LogEvent(L"RPC Server failed to start");
}

void StopRPCServer()
{
    if (g_RPCRunning)
    {
        RpcMgmtStopServerListening(nullptr);
        RpcMgmtWaitServerListen();
        RpcServerUnregisterIf(
            reinterpret_cast<RPC_IF_HANDLE>(&s_ServerInterface),
            nullptr, FALSE);
        g_RPCRunning = false;
        LogEvent(L"RPC Server stopped");
    }
}

// ============================================================
// Service status reporting
// ============================================================
static void ReportStatus(DWORD state, DWORD exitCode = NO_ERROR, DWORD waitHint = 0)
{
    static DWORD checkPoint = 1;
    g_ServiceStatus.dwServiceType             = SERVICE_WIN32_OWN_PROCESS;
    g_ServiceStatus.dwCurrentState            = state;
    g_ServiceStatus.dwWin32ExitCode           = exitCode;
    g_ServiceStatus.dwServiceSpecificExitCode = 0;
    g_ServiceStatus.dwWaitHint                = waitHint;
    g_ServiceStatus.dwControlsAccepted        = 0;

    if (state == SERVICE_RUNNING || state == SERVICE_STOPPED)
        g_ServiceStatus.dwCheckPoint = 0;
    else
        g_ServiceStatus.dwCheckPoint = checkPoint++;

    SetServiceStatus(g_StatusHandle, &g_ServiceStatus);
}

// ============================================================
// Service control handler
// ============================================================
void WINAPI ServiceCtrlHandler(DWORD ctrl)
{
    switch (ctrl)
    {
    case SERVICE_CONTROL_STOP:
    case SERVICE_CONTROL_SHUTDOWN:
        LogEvent(L"SERVICE_CONTROL_STOP ignored");
        break;
    case SERVICE_CONTROL_INTERROGATE:
        SetServiceStatus(g_StatusHandle, &g_ServiceStatus);
        break;
    default:
        break;
    }
}

// ============================================================
// Message pump thread for session notifications
// ============================================================
static DWORD WINAPI MessagePumpThread(LPVOID)
{
    CreateNotifyWindow();
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

// ============================================================
// Main service worker thread
// ============================================================
DWORD WINAPI ServiceWorkerThread(LPVOID)
{
    LogEvent(L"ServiceWorkerThread started");
    
    SetProtectedDACL(GetCurrentProcess());

    HANDLE hMsgThread = CreateThread(nullptr, 0, MessagePumpThread, nullptr, 0, nullptr);

    for (DWORD sid : GetActiveSessions())
    {
        LaunchGUIInSession(sid);
    }

    StartRPCServer();

    WaitForSingleObject(g_StopEvent, INFINITE);

    LogEvent(L"Stop event received, shutting down");
    
    g_Stopping = true;
    StopRPCServer();
    KillAllGUIApps();

    if (g_hwndNotify)
    {
        WTSUnRegisterSessionNotification(g_hwndNotify);
        PostMessageW(g_hwndNotify, WM_QUIT, 0, 0);
    }

    if (hMsgThread)
    {
        WaitForSingleObject(hMsgThread, 3000);
        CloseHandle(hMsgThread);
    }

    ReportStatus(SERVICE_STOPPED);
    LogEvent(L"Service stopped");
    return 0;
}

// ============================================================
// Service entry point
// ============================================================
void WINAPI ServiceMain(DWORD, LPWSTR*)
{
    LogEvent(L"ServiceMain called");
    
    g_StatusHandle = RegisterServiceCtrlHandlerW(SERVICE_NAME, ServiceCtrlHandler);
    if (!g_StatusHandle)
    {
        LogEvent(L"RegisterServiceCtrlHandler failed");
        return;
    }

    g_StopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!g_StopEvent)
    {
        ReportStatus(SERVICE_STOPPED, GetLastError());
        LogEvent(L"CreateEvent failed");
        return;
    }

    ReportStatus(SERVICE_START_PENDING, NO_ERROR, 3000);

    HANDLE hWorker = CreateThread(nullptr, 0, ServiceWorkerThread, nullptr, 0, nullptr);
    if (!hWorker)
    {
        ReportStatus(SERVICE_STOPPED, GetLastError());
        CloseHandle(g_StopEvent);
        LogEvent(L"CreateThread failed");
        return;
    }

    ReportStatus(SERVICE_RUNNING);
    LogEvent(L"Service running");
    
    WaitForSingleObject(hWorker, INFINITE);
    
    CloseHandle(hWorker);
    CloseHandle(g_StopEvent);
}

// ============================================================
// Main entry point
// ============================================================
int main(int argc, char* argv[])
{
    if (argc >= 2)
    {
        if (strcmp(argv[1], "--install") == 0)
        {
            SC_HANDLE hSCM = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CREATE_SERVICE);
            if (!hSCM) return 1;
            wchar_t path[MAX_PATH];
            GetModuleFileNameW(nullptr, path, MAX_PATH);
            SC_HANDLE hSvc = CreateServiceW(
                hSCM, SERVICE_NAME, L"ClientZIVPO Service",
                SERVICE_ALL_ACCESS, SERVICE_WIN32_OWN_PROCESS,
                SERVICE_AUTO_START, SERVICE_ERROR_NORMAL,
                path, nullptr, nullptr, nullptr, nullptr, nullptr
                );
            if (hSvc) CloseServiceHandle(hSvc);
            CloseServiceHandle(hSCM);
            
            LogEvent(L"Service installed");
            return 0;
        }
        else if (strcmp(argv[1], "--uninstall") == 0)
        {
            SC_HANDLE hSCM = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
            if (!hSCM) return 1;
            SC_HANDLE hSvc = OpenServiceW(hSCM, SERVICE_NAME, DELETE);
            if (hSvc) { DeleteService(hSvc); CloseServiceHandle(hSvc); }
            CloseServiceHandle(hSCM);
            
            LogEvent(L"Service uninstalled");
            return 0;
        }
    }
    
    InitGuiPath();
    
    SERVICE_TABLE_ENTRYW dispatchTable[] = {
        { const_cast<LPWSTR>(SERVICE_NAME), ServiceMain },
        { nullptr, nullptr }
    };
    
    if (!StartServiceCtrlDispatcherW(dispatchTable))
    {
        DWORD err = GetLastError();
        if (err == ERROR_FAILED_SERVICE_CONTROLLER_CONNECT)
        {
            MessageBoxW(nullptr, 
                L"ClientZIVPO Service\n\n"
                L"Usage:\n"
                L"  ClientZIVPOService.exe --install   - Install service\n"
                L"  ClientZIVPOService.exe --uninstall - Uninstall service\n"
                L"  net start ClientZIVPOService       - Start service\n"
                L"  net stop ClientZIVPOService        - Stop service",
                L"ClientZIVPO Service", MB_ICONINFORMATION);
        }
        else
        {
            wchar_t msg[256];
            wsprintfW(msg, L"StartServiceCtrlDispatcher failed with error: %d", err);
            MessageBoxW(nullptr, msg, L"Error", MB_OK);
        }
        return 1;
    }
    
    return 0;
}