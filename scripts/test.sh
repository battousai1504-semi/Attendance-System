#!/usr/bin/env bash
# Runs every automated test that needs no hardware.
#   scripts/test.sh            v4 host and page tests + v3 legacy suites
#   scripts/test.sh --v4-only  v4 tests only
set -euo pipefail

repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${repo}/build/host-tests"

echo "== v4 firmware host tests"
mkdir -p "${build}/tmp"
cmake -S "${repo}/firmware/test/host" -B "${build}" -DCMAKE_BUILD_TYPE=Debug >/dev/null
cmake --build "${build}" --parallel >/dev/null
TEST_TMPDIR="${build}/tmp" "${build}/host_tests"

echo "== v4 setup page in a real browser"
node "${repo}/firmware/test/page/test_page.mjs"

echo "== v4 server"
node --test --test-reporter=dot "${repo}"/backend/test/*.test.mjs

if [[ "${1:-}" == "--v4-only" ]]; then
    exit 0
fi

# The deployed backend and dashboard are still v3 until rewrite phase 4.
echo "== v3 legacy suites"
bash "${repo}/legacy/tests/host/run_tests.sh" >/dev/null 2>&1
node "${repo}/legacy/tests/apps_script/test_code.js" | tail -1
node "${repo}/legacy/tests/apps_script/test_dashboard_html.js" | tail -1
echo "All tests passed"
