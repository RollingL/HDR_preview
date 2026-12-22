#pragma once
#include <functional>
#include <windows.h>

namespace hdr {

// Windows only. Tells when the drive that holds an open folder is about to be
// ejected. Windows asks every program with an open handle on the drive first;
// unless the handle is closed before the answer, the user is told that the
// device is in use.
class EjectNotice {
public:
    // `leaving`: close every handle on the drive before returning.
    // `staying`: the drive was not ejected after all.
    // Both are called on the thread that created this object, which needs an
    // event loop, and must not delete this object.
    EjectNotice(HANDLE folder, std::function<void()> leaving, std::function<void()> staying);
    ~EjectNotice();
    EjectNotice(const EjectNotice &) = delete;
    EjectNotice &operator=(const EjectNotice &) = delete;

    // The hidden window that receives the question, for tests.
    static constexpr const wchar_t *WindowClass = L"HDRShelfEjectNotice";

private:
    static LRESULT CALLBACK receive(HWND window, UINT message, WPARAM event, LPARAM data);

    std::function<void()> leaving_;
    std::function<void()> staying_;
    HWND window_ = nullptr;
    HDEVNOTIFY registration_ = nullptr;
};

} // namespace hdr
