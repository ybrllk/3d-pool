#include "app/update/windows_update.hpp"

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// After windows.h
#include <shellapi.h>
#include <winhttp.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <optional>
#include <vector>

namespace snooker::update {

namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

constexpr const wchar_t* kEventVariable = L"POOL_UPDATE_EVENT";

std::wstring wide(const std::string& ascii) { return {ascii.begin(), ascii.end()}; }

struct CloseHttp {
    void operator()(void* h) const { WinHttpCloseHandle(h); }
};
using Http = std::unique_ptr<void, CloseHttp>;
struct CloseAny {
    void operator()(void* h) const { CloseHandle(h); }
};
using Handle = std::unique_ptr<void, CloseAny>;

class WinWeb : public Web {
public:
    WinWeb(const std::string& host, int port, bool secure) : host_(wide(host)), port_(static_cast<INTERNET_PORT>(port)), secure_(secure) {}

    bool get(const std::string& path, double seconds, const std::function<bool(const char*, std::size_t)>& piece) override {
        const auto end = Clock::now() + std::chrono::milliseconds(static_cast<long long>(seconds * 1000.0));
        const auto left = [&] { // ms
            if (seconds <= 0.0) return 10'000;
            return static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(end - Clock::now()).count());
        };
        Http session(WinHttpOpen(L"BlackEight", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
        if (!session) session.reset(WinHttpOpen(L"BlackEight", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
        const int wait = left();
        if (!session || wait <= 0 || !WinHttpSetTimeouts(session.get(), wait, wait, wait, wait)) return false;
        DWORD first = static_cast<DWORD>(wait); // For the start of the answer: a limit of its own, else 90 s
        WinHttpSetOption(session.get(), WINHTTP_OPTION_RECEIVE_RESPONSE_TIMEOUT, &first, sizeof(first));
        const Http connection(WinHttpConnect(session.get(), host_.c_str(), port_, 0));
        if (!connection) return false;
        const Http request(WinHttpOpenRequest(connection.get(), L"GET", wide(path).c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                              WINHTTP_FLAG_REFRESH | (secure_ ? WINHTTP_FLAG_SECURE : 0UL)));
        if (!request) return false;
        DWORD never = WINHTTP_OPTION_REDIRECT_POLICY_NEVER, off = WINHTTP_DISABLE_COOKIES;
        if (!WinHttpSetOption(request.get(), WINHTTP_OPTION_REDIRECT_POLICY, &never, sizeof(never))) return false;
        WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof(off));
        if (!WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) return false;
        const auto patience = [&] {
            DWORD ms = static_cast<DWORD>(std::max(left(), 0));
            return ms > 0 && WinHttpSetOption(request.get(), WINHTTP_OPTION_RECEIVE_TIMEOUT, &ms, sizeof(ms)) &&
                   WinHttpSetOption(request.get(), WINHTTP_OPTION_RECEIVE_RESPONSE_TIMEOUT, &ms, sizeof(ms));
        };
        if (!patience() || !WinHttpReceiveResponse(request.get(), nullptr) || number(request.get(), WINHTTP_QUERY_STATUS_CODE) != 200U) return false;
        const auto promised = number(request.get(), WINHTTP_QUERY_CONTENT_LENGTH);
        uint64_t have = 0;
        std::vector<char> buffer(64 * 1024);
        for (;;) {
            DWORD got = 0;
            if (!patience() || !WinHttpReadData(request.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &got)) return false;
            if (got == 0) break;
            have += got;
            if (!piece(buffer.data(), got)) return false;
        }
        return !promised || have == *promised;
    }

private:
    static std::optional<uint64_t> number(HINTERNET request, DWORD what) {
        DWORD value = 0, size = sizeof(value);
        if (!WinHttpQueryHeaders(request, what | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &value, &size, WINHTTP_NO_HEADER_INDEX)) return std::nullopt;
        return value;
    }

    std::wstring host_;
    INTERNET_PORT port_;
    bool secure_;
};

class WinPc : public Pc {
public:
    explicit WinPc(double startSeconds) : startMs_(static_cast<DWORD>(startSeconds * 1000.0)) {}

    // A virus scanner or a cloud folder may hold a new file for a moment
    bool rename(const fs::path& from, const fs::path& to) override {
        for (int i = 0; i < 20; ++i) {
            if (MoveFileExW(from.c_str(), to.c_str(), 0)) return true;
            const DWORD why = GetLastError();
            if (why != ERROR_SHARING_VIOLATION && why != ERROR_LOCK_VIOLATION && why != ERROR_ACCESS_DENIED) return false;
            Sleep(100);
        }
        return false;
    }

    bool remove(const fs::path& file) override {
        if (DeleteFileW(file.c_str())) return true;
        const DWORD why = GetLastError();
        return why == ERROR_FILE_NOT_FOUND || why == ERROR_PATH_NOT_FOUND;
    }

    bool start(const fs::path& exe) override {
        static int count = 0;
        const std::wstring name = L"Local\\BlackEight-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) + L"-" + std::to_wstring(++count);
        const Handle running(CreateEventW(nullptr, TRUE, FALSE, name.c_str()));
        if (!running) return false;
        std::wstring command = L"\"" + exe.wstring() + L"\"";
        STARTUPINFOW how{};
        how.cb = sizeof(how);
        PROCESS_INFORMATION made{};
        SetEnvironmentVariableW(kEventVariable, name.c_str());
        const BOOL ok = CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &how, &made);
        SetEnvironmentVariableW(kEventVariable, nullptr);
        if (!ok) return false;
        const Handle process(made.hProcess), thread(made.hThread);
        AllowSetForegroundWindow(made.dwProcessId);
        const std::array<HANDLE, 2> either{running.get(), process.get()};
        if (WaitForMultipleObjects(2, either.data(), FALSE, startMs_) == WAIT_OBJECT_0) return true;
        TerminateProcess(process.get(), 1); // Else two games would run, and the file could not go
        WaitForSingleObject(process.get(), 5000);
        return false;
    }

private:
    DWORD startMs_;
};

} // namespace

std::unique_ptr<Web> windowsWeb(const std::string& host, int port, bool secure) { return std::make_unique<WinWeb>(host, port, secure); }
std::unique_ptr<Pc> windowsPc(double startSeconds) { return std::make_unique<WinPc>(startSeconds); }

fs::path ownExe() {
    std::wstring name(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size()));
        if (n == 0) return {};
        if (n < name.size()) {
            name.resize(n);
            return name;
        }
        name.resize(name.size() * 2);
    }
}

void sayRunning() {
    std::array<wchar_t, 128> name{};
    const DWORD n = GetEnvironmentVariableW(kEventVariable, name.data(), static_cast<DWORD>(name.size()));
    if (n == 0 || n >= name.size()) return;
    SetEnvironmentVariableW(kEventVariable, nullptr);
    const Handle event(OpenEventW(EVENT_MODIFY_STATE, FALSE, name.data()));
    if (event) SetEvent(event.get());
}

void openSite() { ShellExecuteW(nullptr, L"open", (L"https://" + wide(kSite)).c_str(), nullptr, nullptr, SW_SHOWNORMAL); }

} // namespace snooker::update

#else

namespace snooker::update {

std::unique_ptr<Web> windowsWeb(const std::string&, int, bool) { return nullptr; }
std::unique_ptr<Pc> windowsPc(double) { return nullptr; }
std::filesystem::path ownExe() { return {}; }
void sayRunning() {}
void openSite() {}

} // namespace snooker::update

#endif
