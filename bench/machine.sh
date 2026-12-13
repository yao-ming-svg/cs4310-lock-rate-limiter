#!/bin/bash
# AI assistance: drafted and revised with Claude (Anthropic); built and run by the author. See README.md.
# Writes results/machine.txt: the machine every number in the report came from.
source "$(dirname "$0")/common.sh"
{
  echo "date:           $(date -u +%Y-%m-%dT%H:%M:%SZ)"
  echo "os:             $(. /etc/os-release 2>/dev/null; echo "${PRETTY_NAME:-unknown}")"
  echo "kernel:         $(uname -sr)"
  echo "cpu:            $(grep -m1 'model name' /proc/cpuinfo | cut -d: -f2- | sed 's/^ //')"
  echo "logical cpus:   $(nproc)"
  echo "cores/socket:   $(lscpu | awk -F: '/Core\(s\) per socket/{gsub(/ /,"",$2);print $2}')   threads/core: $(lscpu | awk -F: '/Thread\(s\) per core/{gsub(/ /,"",$2);print $2}')   sockets: $(lscpu | awk -F: '/Socket\(s\)/{gsub(/ /,"",$2);print $2}')"
  echo "ram:            $(awk '/MemTotal/{printf "%.1f GiB", $2/1048576}' /proc/meminfo)"
  echo "compiler:       $(gcc --version | head -1)"
  echo "flags:          -std=c11 -O2 -Wall -Wextra -pthread"
  echo "run settings:   ${SECS} s per run, ${REPS} runs per cell, threads = ${THREADS}, long critical section = ${LONG_CS} loop iterations, spin_limit = ${SPIN}"
  grep -qi microsoft /proc/version && echo "note:           running under WSL2 (virtualised scheduler)"
  echo "power:          $(cat /sys/class/power_supply/AC*/online 2>/dev/null | head -1 | sed 's/1/AC power/;s/0/battery/')"
} > "$RES/machine.txt"
cat "$RES/machine.txt"
