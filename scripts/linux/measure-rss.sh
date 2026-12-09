#!/usr/bin/env bash
# Prints the memory of a running process.
#   VmRSS: resident memory, what top shows (includes shared libraries in full).
#   Pss:   proportional share of the shared libraries, the fair number to compare two programs.
# Usage: scripts/linux/measure-rss.sh <pid>
set -euo pipefail

if [[ $# -ne 1 ]]; then
    echo "usage: $0 <pid>" >&2
    exit 2
fi

PID="$1"
STATUS="/proc/${PID}/status"
ROLLUP="/proc/${PID}/smaps_rollup"

if [[ ! -r "$STATUS" ]]; then
    echo "error: process ${PID} not found" >&2
    exit 1
fi

rss_kb=$(awk '/^VmRSS:/ {print $2}' "$STATUS")
threads=$(awk '/^Threads:/ {print $2}' "$STATUS")
pss_kb=$(awk '/^Pss:/ {print $2}' "$ROLLUP" 2>/dev/null || true)
pss_kb="${pss_kb:-0}"

awk -v pid="$PID" -v rss="$rss_kb" -v pss="$pss_kb" -v threads="$threads" 'BEGIN {
    printf "pid=%s  VmRSS=%.1f MB  Pss=%.1f MB  threads=%s\n", pid, rss / 1024, pss / 1024, threads
}'
