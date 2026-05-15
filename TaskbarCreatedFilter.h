#ifndef TASKBARCREATEDFILTER_H
#define TASKBARCREATEDFILTER_H

#include <QAbstractNativeEventFilter>
#include <windows.h>
#include <functional>

class TaskbarCreatedFilter : public QAbstractNativeEventFilter
{
public:
    using Callback = std::function<void()>;

    explicit TaskbarCreatedFilter(Callback callback)
        : m_callback(callback)
    {
        // Регистрируем системное сообщение Windows,
        // которое приходит когда Explorer пересоздаёт панель задач
        m_taskbarCreatedMsg = RegisterWindowMessageW(L"TaskbarCreated");
    }

    bool nativeEventFilter(const QByteArray &eventType,
                           void *message,
                           qintptr *result) override
    {
        Q_UNUSED(result)
        if (eventType == "windows_generic_MSG" ||
            eventType == "windows_dispatcher_MSG")
        {
            MSG *msg = static_cast<MSG *>(message);
            if (msg->message == m_taskbarCreatedMsg && m_callback) {
                m_callback(); // вызываем restoreTray()
            }
        }
        return false; // false = не блокируем событие
    }

private:
    UINT m_taskbarCreatedMsg;
    Callback m_callback;
};

#endif // TASKBARCREATEDFILTER_H