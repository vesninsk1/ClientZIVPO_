#pragma once
// servicebridge.h
// RPC client interface for communicating with ClientZIVPO service via ALPC.

#include <windows.h>
#include <rpc.h>
#include <rpcndr.h>

#pragma comment(lib, "rpcrt4.lib")

// Interface UUID - must match server definition
// {6BFFD098-A112-3610-9833-46C3F87E345A}
static const GUID IID_ISvcControl =
    {0x6BFFD098,0xA112,0x3610,{0x98,0x33,0x46,0xC3,0xF8,0x7E,0x34,0x5A}};

// ============================================================
// Client-side RPC binding + StopService call
// ============================================================
class ServiceBridge
{
public:
    // Send stop request to service via RPC/ALPC.
    // Returns true if service confirmed stop (user confirmed on Secure Desktop).
    static bool RequestStop()
    {
        RPC_WSTR binding = nullptr;
        RPC_STATUS status;

        // Compose binding string for ncalrpc (ALPC) transport
        status = RpcStringBindingComposeW(
            nullptr,
            reinterpret_cast<RPC_WSTR>(const_cast<wchar_t*>(L"ncalrpc")),
            nullptr,
            reinterpret_cast<RPC_WSTR>(const_cast<wchar_t*>(L"ClientZIVPOEndpoint")),
            nullptr,
            &binding
        );
        if (status != RPC_S_OK) return false;

        handle_t hBinding = nullptr;
        status = RpcBindingFromStringBindingW(binding, &hBinding);
        RpcStringFreeW(&binding);
        if (status != RPC_S_OK) return false;

        // Get current session ID to pass to server
        DWORD sessionId = 0;
        ProcessIdToSessionId(GetCurrentProcessId(), &sessionId);

        // Make the RPC call - marshal manually to match server stub
        long result = -1;
	try
        {
            result = CallStopService(hBinding, static_cast<long>(sessionId));
        }
        catch (...)
        {
            result = -1;
        }

        RpcBindingFree(&hBinding);
        return (result == 0);
    }

private:
    // Minimal client-side stub call.
    // We call the server procedure using raw RPC message passing.
    static long CallStopService(handle_t hBinding, long sessionId)
    {
        RPC_MESSAGE msg = {};
        msg.Handle       = hBinding;
        msg.RpcFlags     = 0;

        // Procedure number 0, interface GUID matches server
        RPC_CLIENT_INTERFACE clientIf = {};
        clientIf.Length = sizeof(clientIf);
        clientIf.InterfaceId.SyntaxGUID = IID_ISvcControl;
        clientIf.InterfaceId.SyntaxVersion = {1, 0};
        // NDR transfer syntax
        clientIf.TransferSyntax.SyntaxGUID =
            {0x8A885D04,0x1CEB,0x11C9,{0x9F,0xE8,0x08,0x00,0x2B,0x10,0x48,0x60}};
        clientIf.TransferSyntax.SyntaxVersion = {2, 0};

        msg.RpcInterfaceInformation = reinterpret_cast<PRPC_CLIENT_INTERFACE>(&clientIf);
        msg.ProcNum    = 0;  // StopService is procedure 0
        msg.BufferLength = sizeof(long);

        RPC_STATUS status = I_RpcGetBuffer(&msg);
        if (status != RPC_S_OK) return -1;

        // Marshal input parameter
        memcpy(msg.Buffer, &sessionId, sizeof(long));

        // Send the call
        status = I_RpcSendReceive(&msg);
        if (status != RPC_S_OK)
        {
            I_RpcFreeBuffer(&msg);
            return -1;
        }

        // Unmarshal output
        long result = -1;
        if (msg.BufferLength >= sizeof(long))
            memcpy(&result, msg.Buffer, sizeof(long));

        I_RpcFreeBuffer(&msg);
        return result;
    }
};
