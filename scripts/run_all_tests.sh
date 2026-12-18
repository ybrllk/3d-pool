#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

BUILD_DIR="${REPO_ROOT}/build-linux"
WIN_BUILD_DIR="${REPO_ROOT}/build-win"
SKIP_BUILD=0
SKIP_GL_E2E=0
RUN_WINDOWS=0
PREVIEWS_DIR=""

usage() {
    cat <<'EOF'
Usage: scripts/run_all_tests.sh [OPTIONS]

Unified verification runner for 3d-pool:
  1. Linux CMake Release configure & build (-DPOOL_BUILD_E2E_TESTS=ON)
  2. Catch2 Unit + E2E Tiers 1-4 + AI Soak via CTest
  3. Dual-viewport headless Mesa GL E2E (1440x900 & 1280x720) via scripts/run_e2e.py
  4. Optional 11-shot visual preview PNG gallery capture & validation
  5. Optional MinGW-w64 Windows x64 standalone .exe cross-compile & DLL audit

Options:
  --build-dir <dir>      Linux CMake build directory (default: build-linux)
  --win-build-dir <dir>  Windows MinGW build directory (default: build-win)
  --skip-build           Skip Linux CMake configure/build step
  --skip-gl-e2e          Skip headless Mesa OpenGL --e2e-suite verification
  --previews <dir>       Capture & validate 11 visual preview PNGs into <dir>
  --windows              Cross-compile Windows x64 .exe and audit DLL imports
  -h, --help             Show this help message and exit
EOF
}

resolve_path() {
    local p="$1"
    if [[ "$p" = /* ]]; then
        printf '%s\n' "$p"
    else
        printf '%s\n' "${REPO_ROOT}/${p}"
    fi
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --build-dir)
            [[ $# -ge 2 ]] || { echo "[run_all_tests] ERROR: --build-dir requires a value" >&2; exit 2; }
            BUILD_DIR="$(resolve_path "$2")"
            shift 2
            ;;
        --win-build-dir)
            [[ $# -ge 2 ]] || { echo "[run_all_tests] ERROR: --win-build-dir requires a value" >&2; exit 2; }
            WIN_BUILD_DIR="$(resolve_path "$2")"
            shift 2
            ;;
        --skip-build)
            SKIP_BUILD=1
            shift
            ;;
        --skip-gl-e2e)
            SKIP_GL_E2E=1
            shift
            ;;
        --windows)
            RUN_WINDOWS=1
            shift
            ;;
        --previews)
            [[ $# -ge 2 ]] || { echo "[run_all_tests] ERROR: --previews requires a directory" >&2; exit 2; }
            PREVIEWS_DIR="$(resolve_path "$2")"
            shift 2
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "[run_all_tests] ERROR: Unknown option: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
done

NPROC="$(nproc 2>/dev/null || echo 4)"
CMAKE_GEN_ARGS=()
if command -v ninja >/dev/null 2>&1; then
    CMAKE_GEN_ARGS=(-G Ninja)
fi

detect_linux_app_bin() {
    if [[ -x "${BUILD_DIR}/3d-pool" ]]; then
        printf '%s\n' "${BUILD_DIR}/3d-pool"
    elif [[ -x "${BUILD_DIR}/snooker" ]]; then
        echo "[run_all_tests] NOTICE: Using legacy binary name ${BUILD_DIR}/snooker (3d-pool not yet present)." >&2
        printf '%s\n' "${BUILD_DIR}/snooker"
    else
        echo "[run_all_tests] ERROR: Linux app binary not found in ${BUILD_DIR} (expected 3d-pool or snooker)." >&2
        return 1
    fi
}

audit_windows_dlls() {
    local exe_path="$1"
    local objdump_bin=""
    if command -v x86_64-w64-mingw32-objdump >/dev/null 2>&1; then
        objdump_bin="x86_64-w64-mingw32-objdump"
    elif command -v objdump >/dev/null 2>&1; then
        objdump_bin="objdump"
    else
        echo "[run_all_tests] ERROR: x86_64-w64-mingw32-objdump / objdump not found for DLL audit." >&2
        return 1
    fi

    if [[ ! -s "$exe_path" ]]; then
        echo "[run_all_tests] ERROR: Windows executable missing or empty: ${exe_path}" >&2
        return 1
    fi

    # Verify PE 'MZ' header magic bytes
    local magic=""
    magic="$(head -c 2 "$exe_path" | od -An -tx1 | tr -d ' \n')"
    if [[ "$magic" != "4d5a" ]]; then
        echo "[run_all_tests] ERROR: ${exe_path} is not a valid PE executable (magic=${magic})." >&2
        return 1
    fi

    local dlls=""
    dlls="$("$objdump_bin" -p "$exe_path" | awk '/DLL Name:/ {print $3}')"
    if [[ -z "$dlls" ]]; then
        echo "[run_all_tests] ERROR: No DLL imports parsed from ${exe_path}." >&2
        return 1
    fi

    echo "[run_all_tests] Auditing PE DLL imports for ${exe_path}:"
    local bad_count=0
    while IFS= read -r dll; do
        [[ -z "$dll" ]] && continue
        local lower="${dll,,}"
        echo "  - ${dll}"

        # Hard-fail forbidden MinGW / third-party runtime DLLs
        case "$lower" in
            libgcc*|libstdc++*|libwinpthread*|libraylib*|libglfw*|zlib*|libpng*)
                echo "[run_all_tests] FAIL: Forbidden non-system runtime DLL imported: ${dll}" >&2
                bad_count=$((bad_count + 1))
                continue
                ;;
        esac

        # Case-insensitive standard Windows OS system DLL allowlist
        case "$lower" in
            kernel32.dll|user32.dll|gdi32.dll|winmm.dll|shell32.dll|msvcrt.dll|\
            opengl32.dll|ole32.dll|oleaut32.dll|advapi32.dll|imm32.dll|version.dll|\
            setupapi.dll|avrt.dll|dsound.dll|ksuser.dll|mmdevapi.dll|dwmapi.dll|\
            uxtheme.dll|comctl32.dll|comdlg32.dll|shlwapi.dll|bcrypt.dll|crypt32.dll|\
            rpcrt4.dll|ws2_32.dll|ucrtbase.dll|api-ms-win-*.dll)
                ;;
            *)
                echo "[run_all_tests] FAIL: Unexpected non-allowlisted DLL imported: ${dll}" >&2
                bad_count=$((bad_count + 1))
                ;;
        esac
    done <<< "$dlls"

    if [[ "$bad_count" -ne 0 ]]; then
        echo "[run_all_tests] ERROR: Windows standalone DLL audit failed (${bad_count} violation(s))." >&2
        return 1
    fi
    echo "[run_all_tests] Windows standalone PE & DLL audit PASSED."
}

echo "============================================================================="
echo "[run_all_tests] 3d-pool Automated Verification Pipeline"
echo "  Repo root:     ${REPO_ROOT}"
echo "  Linux build:   ${BUILD_DIR}"
echo "  Skip build:    ${SKIP_BUILD}"
echo "  Skip GL E2E:   ${SKIP_GL_E2E}"
echo "  Previews dir:  ${PREVIEWS_DIR:-<disabled>}"
echo "  Windows build: ${RUN_WINDOWS} (${WIN_BUILD_DIR})"
echo "============================================================================="

# -----------------------------------------------------------------------------
# Stage 1: Linux Configure & Build
# -----------------------------------------------------------------------------
if [[ "$SKIP_BUILD" -eq 0 ]]; then
    echo ""
    echo "[Stage 1] Configuring & building Linux Release targets (POOL_BUILD_E2E_TESTS=ON)..."
    cmake -S "$REPO_ROOT" -B "$BUILD_DIR" "${CMAKE_GEN_ARGS[@]}" \
        -DCMAKE_BUILD_TYPE=Release \
        -DPOOL_BUILD_E2E_TESTS=ON
    cmake --build "$BUILD_DIR" --parallel "$NPROC"
else
    echo ""
    echo "[Stage 1] Skipping Linux build (--skip-build)."
fi

# -----------------------------------------------------------------------------
# Stage 2: CTest (Unit + E2E Tiers 1-4 + AI Soak)
# -----------------------------------------------------------------------------
echo ""
echo "[Stage 2] Running CTest suites in ${BUILD_DIR}..."
ctest --test-dir "$BUILD_DIR" --output-on-failure

if [[ -x "${BUILD_DIR}/pool_soak_test" ]]; then
    if ctest --test-dir "$BUILD_DIR" -N -R '^pool_soak_test$' | grep -q 'Total Tests: 1'; then
        echo "[Stage 2] Confirmed pool_soak_test passed inside CTest."
    else
        echo "[Stage 2] Running standalone pool_soak_test..."
        "${BUILD_DIR}/pool_soak_test" --racks 5 --seed 42
    fi
else
    echo "[Stage 2] NOTICE: pool_soak_test not present in ${BUILD_DIR} (deferred until M1+M2)."
fi

# -----------------------------------------------------------------------------
# Stage 3: Dual-Viewport Headless Mesa GL E2E (1440x900 & 1280x720)
# -----------------------------------------------------------------------------
APP_BIN=""
if [[ "$SKIP_GL_E2E" -eq 0 ]]; then
    echo ""
    echo "[Stage 3] Running headless Mesa GL --e2e-suite (1440x900 & 1280x720)..."
    APP_BIN="$(detect_linux_app_bin)"
    python3 "${REPO_ROOT}/scripts/run_e2e.py" --bin "$APP_BIN"
else
    echo ""
    echo "[Stage 3] Skipping headless GL E2E (--skip-gl-e2e)."
fi

# -----------------------------------------------------------------------------
# Stage 4: Optional Visual Preview PNG Gallery Capture
# -----------------------------------------------------------------------------
if [[ -n "$PREVIEWS_DIR" ]]; then
    echo ""
    echo "[Stage 4] Capturing & validating 11 visual preview PNGs into ${PREVIEWS_DIR}..."
    if [[ -z "$APP_BIN" ]]; then
        APP_BIN="$(detect_linux_app_bin)"
    fi
    python3 "${REPO_ROOT}/scripts/run_e2e.py" \
        --bin "$APP_BIN" \
        --skip-e2e-suite \
        --capture-previews "$PREVIEWS_DIR"
fi

# -----------------------------------------------------------------------------
# Stage 5: Optional MinGW-w64 Windows x64 Cross-Compile & Standalone DLL Audit
# -----------------------------------------------------------------------------
if [[ "$RUN_WINDOWS" -eq 1 ]]; then
    echo ""
    echo "[Stage 5] Cross-compiling Windows x64 executable via MinGW-w64..."
    command -v x86_64-w64-mingw32-g++ >/dev/null 2>&1 || {
        echo "[run_all_tests] ERROR: x86_64-w64-mingw32-g++ not found." >&2
        exit 1
    }
    TOOLCHAIN_FILE="${REPO_ROOT}/cmake/mingw-w64-x86_64.cmake"
    [[ -f "$TOOLCHAIN_FILE" ]] || {
        echo "[run_all_tests] ERROR: Missing toolchain file ${TOOLCHAIN_FILE}" >&2
        exit 1
    }

    cmake -S "$REPO_ROOT" -B "$WIN_BUILD_DIR" "${CMAKE_GEN_ARGS[@]}" \
        -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN_FILE" \
        -DCMAKE_BUILD_TYPE=Release
    cmake --build "$WIN_BUILD_DIR" --parallel "$NPROC"

    WIN_EXE=""
    if [[ -f "${WIN_BUILD_DIR}/3d-pool.exe" ]]; then
        WIN_EXE="${WIN_BUILD_DIR}/3d-pool.exe"
    elif [[ -f "${WIN_BUILD_DIR}/snooker.exe" ]]; then
        echo "[Stage 5] NOTICE: 3d-pool.exe not yet present; auditing legacy ${WIN_BUILD_DIR}/snooker.exe."
        WIN_EXE="${WIN_BUILD_DIR}/snooker.exe"
    else
        echo "[run_all_tests] ERROR: No Windows .exe found in ${WIN_BUILD_DIR}." >&2
        exit 1
    fi

    ls -lh "$WIN_EXE"
    audit_windows_dlls "$WIN_EXE"
fi

echo ""
echo "============================================================================="
echo "[run_all_tests] ALL REQUESTED VERIFICATION STAGES PASSED."
echo "============================================================================="
