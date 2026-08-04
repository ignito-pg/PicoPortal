#!/usr/bin/env bash
# Builds and runs the host-side PicoPortal unit tests (no Arduino toolchain
# needed; hardware APIs are mocked in mocks/).
set -euo pipefail
cd "$(dirname "$0")"

mkdir -p build
g++ -std=c++17 -Wall -Wextra -I mocks -I ../../src test_picoportal.cpp -o build/tests
./build/tests
