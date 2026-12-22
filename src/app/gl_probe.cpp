#include "app/gl_probe.hpp"

#include "app/branding.hpp"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h> // Part of raylib

#include <cstdio>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace snooker::app {

namespace {

std::string lastGlfwError() {
    const char* text = nullptr;
    glfwGetError(&text);
    return text ? text : "unknown graphics error";
}

} // namespace

std::string probeOpenGL33() {
    glfwSetErrorCallback(nullptr);
    if (glfwInit() != GLFW_TRUE) return lastGlfwError();
    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_FALSE);
    std::string error;
    GLFWwindow* window = glfwCreateWindow(64, 64, brand::kName, nullptr, nullptr);
    if (window) {
        // GLFW stays initialised for raylib: closing the last connection to the display here can
        // make a display server reset, and InitWindow would then crash on a dead display.
        glfwDestroyWindow(window);
    } else {
        error = lastGlfwError();
        glfwTerminate();
    }
    return error;
}

void showFatalError(const std::string& message) {
    std::fprintf(stderr, "%s: %s\n", brand::kName, message.c_str());
#ifdef _WIN32
    const auto wide = [](const char* utf8) {
        std::wstring w(static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0)), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w.data(), static_cast<int>(w.size()));
        return w;
    };
    MessageBoxW(nullptr, wide(message.c_str()).c_str(), wide(brand::kName).c_str(), MB_OK | MB_ICONERROR);
#endif
}

} // namespace snooker::app
