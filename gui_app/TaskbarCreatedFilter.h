#pragma once
// TaskbarCreatedFilter.h
// Native event filter to detect Explorer restart (WM_TASKBARCREATED)

#include <QAbstractNativeEventFilter>
#include <functional>
#include <windows.h>

class TaskbarCreatedFilter : public QAbstractNativeEventFilter
{
public:
    explicit TaskbarCreatedFilter(std::function<void()> callback)
        : m_callback(std::move(callback))
        , m_taskbarCreatedMsg(RegisterWindowMessageW(L"TaskbarCreated"))
    {}

    bool nativeEventFilter(const QByteArray& /*eventType*/,
                           void* message,
                           qintptr* /*result*/) override
    {
        MSG* msg = static_cast<MSG*>(message);
        if (msg->message == m_taskbarCreatedMsg)
        {
            if (m_callback) m_callback();
        }
        return false;
    }

private:
    std::function<void()> m_callback;
    UINT m_taskbarCreatedMsg;
};
