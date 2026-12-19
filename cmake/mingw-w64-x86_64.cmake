# CMake toolchain file for cross-compiling standalone 64-bit Windows .exe from Linux via MinGW-w64
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(TOOLCHAIN_PREFIX x86_64-w64-mingw32)

# Prefer the POSIX thread model (full std::thread / std::mutex support for the AI worker);
# -static links winpthread into the .exe, so no DLL ships.
find_program(_MINGW_GCC_POSIX ${TOOLCHAIN_PREFIX}-gcc-posix)
find_program(_MINGW_GXX_POSIX ${TOOLCHAIN_PREFIX}-g++-posix)
if(_MINGW_GCC_POSIX AND _MINGW_GXX_POSIX)
    set(CMAKE_C_COMPILER ${_MINGW_GCC_POSIX})
    set(CMAKE_CXX_COMPILER ${_MINGW_GXX_POSIX})
else()
    set(CMAKE_C_COMPILER ${TOOLCHAIN_PREFIX}-gcc)
    set(CMAKE_CXX_COMPILER ${TOOLCHAIN_PREFIX}-g++)
endif()
set(CMAKE_RC_COMPILER ${TOOLCHAIN_PREFIX}-windres)

set(CMAKE_FIND_ROOT_PATH /usr/${TOOLCHAIN_PREFIX})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
