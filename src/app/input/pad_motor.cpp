#include "app/input/pad_motor.hpp"

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// After windows.h
extern "C" { // MinGW's header does not say so itself
#include <hidsdi.h>
}
#include <setupapi.h>
#include <xinput.h>

#include <chrono>
#include <cstring>
#include <string>

namespace snooker::input {

namespace {

// Xbox-type pads, and any pad that Steam presents as one. Looked up while running, so that the game also
// starts on a PC without it.
class XboxPads {
public:
    XboxPads() {
        for (const char* name : {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"}) {
            dll_ = LoadLibraryExA(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (!dll_) continue;
            get_ = symbol<Get>("XInputGetState");
            set_ = symbol<Set>("XInputSetState");
            if (get_ && set_) return;
            get_ = nullptr;
            set_ = nullptr;
            FreeLibrary(dll_);
            dll_ = nullptr;
        }
    }
    ~XboxPads() {
        if (dll_) FreeLibrary(dll_);
    }
    XboxPads(const XboxPads&) = delete;
    XboxPads& operator=(const XboxPads&) = delete;

    int find(const PadRaw& used) const {
        if (!get_) return -1;
        std::array<std::optional<PadRaw>, kMaxPads> pads{};
        for (DWORD i = 0; i < static_cast<DWORD>(kMaxPads); ++i) {
            XINPUT_STATE st{};
            if (get_(i, &st) == ERROR_SUCCESS) pads[i] = rawOf(st.Gamepad);
        }
        return samePad(used, pads);
    }
    void send(int index, const Motors& m) const {
        if (!set_ || index < 0) return;
        XINPUT_VIBRATION v{};
        v.wLeftMotorSpeed = static_cast<WORD>(m.low * 65535.0); // The heavy one
        v.wRightMotorSpeed = static_cast<WORD>(m.high * 65535.0);
        set_(static_cast<DWORD>(index), &v);
    }

private:
    using Get = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
    using Set = DWORD(WINAPI*)(DWORD, XINPUT_VIBRATION*);

    template <class F>
    F symbol(const char* name) const {
        F f = nullptr;
        const FARPROC p = GetProcAddress(dll_, name);
        static_assert(sizeof(f) == sizeof(p));
        std::memcpy(&f, &p, sizeof(f));
        return f;
    }

    // As pad_reader.cpp reports it: + is down
    static PadRaw rawOf(const XINPUT_GAMEPAD& g) {
        const auto axis = [](SHORT v) { return static_cast<float>(v) / 32767.0f; };
        PadRaw r{};
        r.connected = true;
        r.leftX = axis(g.sThumbLX);
        r.leftY = -axis(g.sThumbLY);
        r.rightX = axis(g.sThumbRX);
        r.rightY = -axis(g.sThumbRY);
        r.l2 = static_cast<float>(g.bLeftTrigger) / 255.0f;
        r.r2 = static_cast<float>(g.bRightTrigger) / 255.0f;
        constexpr struct {
            PadButton to;
            WORD from;
        } kMap[] = {{PadButton::A, XINPUT_GAMEPAD_A},
                    {PadButton::B, XINPUT_GAMEPAD_B},
                    {PadButton::X, XINPUT_GAMEPAD_X},
                    {PadButton::Y, XINPUT_GAMEPAD_Y},
                    {PadButton::L1, XINPUT_GAMEPAD_LEFT_SHOULDER},
                    {PadButton::R1, XINPUT_GAMEPAD_RIGHT_SHOULDER},
                    {PadButton::View, XINPUT_GAMEPAD_BACK},
                    {PadButton::Menu, XINPUT_GAMEPAD_START},
                    {PadButton::LeftStick, XINPUT_GAMEPAD_LEFT_THUMB},
                    {PadButton::RightStick, XINPUT_GAMEPAD_RIGHT_THUMB},
                    {PadButton::Up, XINPUT_GAMEPAD_DPAD_UP},
                    {PadButton::Down, XINPUT_GAMEPAD_DPAD_DOWN},
                    {PadButton::Left, XINPUT_GAMEPAD_DPAD_LEFT},
                    {PadButton::Right, XINPUT_GAMEPAD_DPAD_RIGHT}};
        for (const auto& m : kMap) r.set(m.to, (g.wButtons & m.from) != 0);
        return r;
    }

    HMODULE dll_ = nullptr;
    Get get_ = nullptr;
    Set set_ = nullptr;
};

// A PlayStation pad on its cable.
class CablePad {
public:
    ~CablePad() { close(); }

    void open(PadLink link, uint16_t product) {
        close();
        link_ = link;
        if (link != PadLink::DualShock4 && link != PadLink::DualSense) return;
        GUID hid{};
        HidD_GetHidGuid(&hid);
        const HDEVINFO list = SetupDiGetClassDevsW(&hid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
        if (list == INVALID_HANDLE_VALUE) return;
        int found = 0;
        SP_DEVICE_INTERFACE_DATA item{};
        item.cbSize = sizeof(item);
        for (DWORD i = 0; SetupDiEnumDeviceInterfaces(list, nullptr, &hid, i, &item); ++i) {
            DWORD bytes = 0;
            SetupDiGetDeviceInterfaceDetailW(list, &item, nullptr, 0, &bytes, nullptr);
            if (bytes < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)) continue;
            std::vector<DWORD> room(bytes / sizeof(DWORD) + 1); // Aligned for the structure
            auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(room.data());
            detail->cbSize = sizeof(*detail);
            if (!SetupDiGetDeviceInterfaceDetailW(list, &item, detail, bytes, nullptr, nullptr)) continue;
            // Asked without any access first: other devices, keyboards among them, are not opened for writing
            const HANDLE h = CreateFileW(detail->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (h == INVALID_HANDLE_VALUE) continue;
            std::size_t length = 0;
            const bool match = isPad(h, product, length);
            CloseHandle(h);
            if (!match) continue;
            ++found;
            path_ = detail->DevicePath;
            length_ = length;
        }
        SetupDiDestroyDeviceInfoList(list);
        if (found != 1) return; // Two of the same: no telling which one is being held
        file_ = CreateFileW(path_.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (file_ != INVALID_HANDLE_VALUE) done_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    }

    void send(const Motors& m) {
        if (file_ == INVALID_HANDLE_VALUE || !done_) return;
        const std::vector<uint8_t> report = cableReport(link_, m, length_);
        OVERLAPPED o{};
        o.hEvent = done_;
        ResetEvent(done_);
        bool ok = WriteFile(file_, report.data(), static_cast<DWORD>(report.size()), nullptr, &o) != 0;
        if (!ok && GetLastError() == ERROR_IO_PENDING) {
            const bool inTime = WaitForSingleObject(done_, 100) == WAIT_OBJECT_0;
            if (!inTime) CancelIoEx(file_, &o);
            DWORD sent = 0;
            ok = GetOverlappedResult(file_, &o, &sent, TRUE) != 0; // `o` and `report` are in use until this returns
        }
        if (!ok) close(); // Pulled out
    }

private:
    static bool isPad(HANDLE h, uint16_t product, std::size_t& length) {
        HIDD_ATTRIBUTES a{};
        a.Size = sizeof(a);
        if (!HidD_GetAttributes(h, &a) || a.VendorID != kSonyVendor || a.ProductID != product) return false;
        PHIDP_PREPARSED_DATA data = nullptr;
        if (!HidD_GetPreparsedData(h, &data)) return false;
        HIDP_CAPS caps{};
        const bool read = HidP_GetCaps(data, &caps) == HIDP_STATUS_SUCCESS;
        HidD_FreePreparsedData(data);
        length = caps.OutputReportByteLength;
        return read && caps.OutputReportByteLength > 0 && byCable(caps.InputReportByteLength);
    }

    void close() {
        if (file_ != INVALID_HANDLE_VALUE) CloseHandle(file_);
        if (done_) CloseHandle(done_);
        file_ = INVALID_HANDLE_VALUE;
        done_ = nullptr;
    }

    PadLink link_ = PadLink::None;
    std::wstring path_;
    std::size_t length_ = 0;
    HANDLE file_ = INVALID_HANDLE_VALUE;
    HANDLE done_ = nullptr;
};

} // namespace

void PadMotor::run() {
    const XboxPads xbox;
    CablePad cable;
    PadRaw pad{};
    Motors now{};
    int index = -1;
    const auto send = [&](const Motors& m) {
        if (pad.link == PadLink::Xbox) xbox.send(index, m);
        else cable.send(m);
        now = m;
    };
    unsigned long long heard = 0;
    std::unique_lock lock(mutex_);
    while (!quit_) {
        const auto news = [&] { return quit_ || said_ != heard; };
        if (now.on()) {
            if (!wake_.wait_for(lock, std::chrono::milliseconds(250), news)) { // The game has stalled
                lock.unlock();
                send({});
                lock.lock();
                continue;
            }
        } else {
            wake_.wait(lock, news);
        }
        if (quit_) break;
        heard = said_;
        const PadRaw next = pad_;
        const Motors want = want_;
        lock.unlock();
        if (next.link != pad.link || next.product != pad.product) {
            if (now.on()) send({});
            pad = next;
            index = -1;
            cable.open(pad.link, pad.product);
        }
        pad = next;
        if (want.on() && !now.on() && pad.link == PadLink::Xbox) index = xbox.find(pad);
        if (want != now) send(want);
        lock.lock();
    }
    lock.unlock();
    if (now.on()) send({});
}

void PadMotor::set(const PadRaw& pad, const Motors& m) {
    {
        const std::lock_guard lock(mutex_);
        const bool samePort = pad.link == pad_.link && pad.product == pad_.product;
        if (samePort && !m.on() && !want_.on()) return; // Nothing to say
        pad_ = pad;
        want_ = m;
        ++said_;
    }
    if (!thread_.joinable()) thread_ = std::thread([this] { run(); });
    wake_.notify_one();
}

void PadMotor::stop() {
    if (!thread_.joinable()) return;
    {
        const std::lock_guard lock(mutex_);
        quit_ = true;
    }
    wake_.notify_one();
    thread_.join();
}

} // namespace snooker::input

#else

namespace snooker::input {
void PadMotor::set(const PadRaw&, const Motors&) {}
void PadMotor::stop() {}
void PadMotor::run() {}
} // namespace snooker::input

#endif
