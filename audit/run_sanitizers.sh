#!/usr/bin/env bash
# Compila el banco con AddressSanitizer+UBSan y con ThreadSanitizer en carpetas aparte y lo ejecuta.
# Uso: audit/run_sanitizers.sh
set -u
cd "$(dirname "$0")/.."
mkdir -p audit/logs
cmake -S . -B build-asan -G Ninja -DHS_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer" -DCMAKE_C_FLAGS="-fsanitize=address,undefined" -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined" -DCMAKE_SHARED_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build build-asan --target AuditBank
ASAN_OPTIONS=detect_leaks=1:halt_on_error=0 UBSAN_OPTIONS=print_stacktrace=1 build-asan/AuditBank_artefacts/RelWithDebInfo/AuditBank all --quick > audit/logs/asan.log 2>&1
cmake -S . -B build-tsan -G Ninja -DHS_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_FLAGS="-fsanitize=thread" -DCMAKE_C_FLAGS="-fsanitize=thread" -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=thread" -DCMAKE_SHARED_LINKER_FLAGS="-fsanitize=thread"
cmake --build build-tsan --target AuditBank
TSAN_OPTIONS=halt_on_error=0 build-tsan/AuditBank_artefacts/RelWithDebInfo/AuditBank all --threads > audit/logs/tsan.log 2>&1
grep -c "ERROR: AddressSanitizer\|runtime error" audit/logs/asan.log; grep -c "WARNING: ThreadSanitizer" audit/logs/tsan.log
