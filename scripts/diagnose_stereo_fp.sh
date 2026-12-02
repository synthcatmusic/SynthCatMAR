#!/usr/bin/env bash
# Diagnostic only: retain all original assertions, even exact equality.
set -euo pipefail
mkdir -p stereo-fp-logs
{
  g++ --version
  uname -a
  ldd --version
  lscpu
} > stereo-fp-logs/environment.txt
cat stereo-fp-logs/environment.txt
source_file=tools/reference/StereoCompressorStandalone.cpp
baseline=0
for variant in default no-contract no-vectorization no-builtin-pow no-inline no-ipa strict-scalar; do
  case "$variant" in
    default) flags=();;
    no-contract) flags=(-ffp-contract=off);;
    no-vectorization) flags=(-fno-tree-vectorize -fno-tree-slp-vectorize);;
    no-builtin-pow) flags=(-fno-builtin-pow);;
    no-inline) flags=(-fno-inline);;
    no-ipa) flags=(-fno-ipa-cp -fno-ipa-sra);;
    strict-scalar) flags=(-ffp-contract=off -fno-tree-vectorize -fno-tree-slp-vectorize -fno-builtin-pow);;
  esac
  result=0
  echo "=== $variant ${flags[*]} ==="
  if g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. "${flags[@]}" "$source_file" -o "/tmp/synthcat-stereo-$variant" > "stereo-fp-logs/$variant.txt" 2>&1; then
    "/tmp/synthcat-stereo-$variant" >> "stereo-fp-logs/$variant.txt" 2>&1 || result=$?
  else
    result=$?
  fi
  echo "exit=$result" >> "stereo-fp-logs/$variant.txt"
  cat "stereo-fp-logs/$variant.txt"
  printf '%s %s\n' "$variant" "$result" >> stereo-fp-logs/summary.txt
  if [[ "$variant" == default ]]; then baseline=$result; fi
done
# Fail the diagnostic if the unchanged baseline failed; no false green.
exit "$baseline"
