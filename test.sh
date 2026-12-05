#!/usr/bin/env bash
set -euo pipefail

cmake -S tests -B build-tests
cmake --build build-tests -j
ctest --test-dir build-tests --output-on-failure
