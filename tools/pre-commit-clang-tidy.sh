#!/usr/bin/env bash
set -euo pipefail

# Wrapper for running clang-tidy on staged files. Exits 0 if compile_commands.json
# is missing so developer workflow isn't blocked; returns non-zero if clang-tidy
# reports issues.

if [ "$#" -eq 0 ]; then
  exit 0
fi

COMPILE_DB="build/analysis/compile_commands.json"
ALT_COMPILE_DB="build/compile_commands.json"
if [ ! -f "$COMPILE_DB" ] && [ ! -f "$ALT_COMPILE_DB" ]; then
  echo "compile_commands.json not found in build/analysis or build; skipping clang-tidy"
  exit 0
fi

RET=0
for file in "$@"; do
  if [ ! -f "$file" ]; then
    continue
  fi
  echo "Running clang-tidy on $file"
  if [ -f "$COMPILE_DB" ]; then
    clang-tidy "$file" -p "$COMPILE_DB" || RET=1
  else
    clang-tidy "$file" -p "$ALT_COMPILE_DB" || RET=1
  fi
done

if [ $RET -ne 0 ]; then
  echo "clang-tidy found issues. Fix them or run 'clang-tidy' locally with -p build/analysis."
  exit $RET
fi

exit 0
