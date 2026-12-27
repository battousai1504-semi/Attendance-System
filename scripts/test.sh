#!/usr/bin/env bash
# Runs every automated test that needs no hardware, all parts side by side.
#   scripts/test.sh            v4 tests + v3 legacy suites
#   scripts/test.sh --v4-only  v4 tests only
set -euo pipefail

repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${repo}/build/host-tests"
logs="$(mktemp -d)"
trap 'rm -rf "${logs}"' EXIT

firmware_host_tests() {
    mkdir -p "${build}/tmp"
    cmake -S "${repo}/firmware/test/host" -B "${build}" -DCMAKE_BUILD_TYPE=Debug >/dev/null
    cmake --build "${build}" --parallel >/dev/null
    TEST_TMPDIR="${build}/tmp" "${build}/host_tests"
}
setup_page() { node "${repo}/firmware/test/page/test_page.mjs"; }
server() { node --test --test-reporter=dot "${repo}"/backend/test/*.test.mjs; }
# The slow tests run apart from the others; the same words pick and skip them.
slow_web="no internet"
web_pages() { node --test --test-reporter=dot --test-skip-pattern="${slow_web}" "${repo}"/web/test/*.test.mjs; }
web_pages_slow() { node --test --test-reporter=dot --test-name-pattern="${slow_web}" "${repo}/web/test/teacher.test.mjs"; }
# The deployed server stays v3 until the new one is installed.
v3_legacy() {
    bash "${repo}/legacy/tests/host/run_tests.sh" >/dev/null 2>&1
    node "${repo}/legacy/tests/apps_script/test_code.js" | tail -1
    node "${repo}/legacy/tests/apps_script/test_dashboard_html.js" | tail -1
}

node "${repo}/backend/build.mjs" >/dev/null
parts=(firmware_host_tests setup_page server web_pages web_pages_slow)
[[ "${1:-}" == "--v4-only" ]] || parts+=(v3_legacy)
declare -A running
for part in "${parts[@]}"; do
    # A subshell with its own -e: a failing command inside a part must count.
    (set -euo pipefail; "${part}"; echo "(${SECONDS} s)") >"${logs}/${part}" 2>&1 &
    running[${part}]=$!
done
failed=()
for part in "${parts[@]}"; do
    wait "${running[${part}]}" || failed+=("${part}")
    echo "== ${part}"
    cat "${logs}/${part}"
done
if ((${#failed[@]})); then
    echo "FAILED: ${failed[*]}"
    exit 1
fi
echo "All tests passed"
