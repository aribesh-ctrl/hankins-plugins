#!/usr/bin/env bash
# Banco de pruebas DSP (A-M) para todos los plugins. Resultados en audit_results/<plugin>.md
# Uso: audit/run_auditbank.sh [--quick] [--threads] [plugin]
set -u
cd "$(dirname "$0")/.."
cmake --build build --target AuditBank || exit 1
BIN=$(find build -name AuditBank -type f -path "*AuditBank_artefacts*" | head -1)
"$BIN" "${3:-all}" "$@" | tee audit/logs/auditbank_$(date +%Y%m%d_%H%M).log
