// What Windows tells about the file: Properties, the Task Manager and the question before it starts.
// These tests carry the same details as the game (cmake/details.rc.in).
#ifdef _WIN32

#include "app/branding.hpp"
#include "app/update/release.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

using namespace snooker;

TEST_CASE("The file says which game it is, and which version", "[update][windows]") {
    char path[MAX_PATH] = {};
    REQUIRE(GetModuleFileNameA(nullptr, path, MAX_PATH) > 0);
    std::vector<char> block(GetFileVersionInfoSizeA(path, nullptr));
    REQUIRE_FALSE(block.empty());
    REQUIRE(GetFileVersionInfoA(path, 0, static_cast<DWORD>(block.size()), block.data()));
    const auto said = [&](const char* what) {
        void* at = nullptr;
        UINT length = 0;
        const std::string name = std::string("\\StringFileInfo\\040904b0\\") + what;
        return VerQueryValueA(block.data(), name.c_str(), &at, &length) && length > 0 ? std::string(static_cast<const char*>(at)) : std::string();
    };
    CHECK(said("ProductName") == app::brand::kName);
    CHECK(said("FileDescription") == app::brand::kName);
    CHECK(said("OriginalFilename") == std::string(app::brand::kName) + ".exe");
    CHECK(said("FileVersion") == std::to_string(update::kRelease));
    CHECK(said("ProductVersion") == std::to_string(update::kRelease));

    void* at = nullptr;
    UINT length = 0;
    REQUIRE(VerQueryValueA(block.data(), "\\", &at, &length));
    const auto* numbers = static_cast<const VS_FIXEDFILEINFO*>(at);
    CHECK(HIWORD(numbers->dwFileVersionMS) == update::kRelease);
}

#endif
