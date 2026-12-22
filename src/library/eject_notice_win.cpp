#include "eject_notice_win.h"
#include <dbt.h>
#include <utility>

namespace hdr {

EjectNotice::EjectNotice(HANDLE folder, std::function<void()> leaving, std::function<void()> staying)
    : leaving_(std::move(leaving)), staying_(std::move(staying))
{
    static const ATOM registered = [] {
        WNDCLASSEXW description = {};
        description.cbSize = sizeof(description);
        description.lpfnWndProc = &EjectNotice::receive;
        description.hInstance = GetModuleHandleW(nullptr);
        description.lpszClassName = WindowClass;
        return RegisterClassExW(&description);
    }();
    if (!registered)
        return;
    window_ = CreateWindowExW(0, WindowClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!window_)
        return;
    SetWindowLongPtrW(window_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    DEV_BROADCAST_HANDLE subject = {};
    subject.dbch_size = sizeof(subject);
    subject.dbch_devicetype = DBT_DEVTYP_HANDLE;
    subject.dbch_handle = folder;
    // Fails for network drives, which nobody ejects.
    registration_ = RegisterDeviceNotificationW(window_, &subject, DEVICE_NOTIFY_WINDOW_HANDLE);
}

EjectNotice::~EjectNotice()
{
    if (registration_)
        UnregisterDeviceNotification(registration_);
    if (window_)
        DestroyWindow(window_);
}

LRESULT CALLBACK EjectNotice::receive(HWND window, UINT message, WPARAM event, LPARAM data)
{
    if (message != WM_DEVICECHANGE)
        return DefWindowProcW(window, message, event, data);
    const auto *notice = reinterpret_cast<const EjectNotice *>(GetWindowLongPtrW(window, GWLP_USERDATA));
    const auto *subject = reinterpret_cast<const DEV_BROADCAST_HDR *>(data);
    if (notice && subject && subject->dbch_devicetype == DBT_DEVTYP_HANDLE) {
        // The second one also comes alone, when the drive is simply pulled out.
        if (event == DBT_DEVICEQUERYREMOVE || event == DBT_DEVICEREMOVECOMPLETE)
            notice->leaving_();
        else if (event == DBT_DEVICEQUERYREMOVEFAILED)
            notice->staying_();
    }
    return TRUE; // "Go ahead."
}

} // namespace hdr
