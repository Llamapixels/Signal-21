#!/bin/sh
# Random play in 4 processes at once: random.sh [shifts each] [first seed]
cd "$(dirname "$0")/../build/Release" || exit 1
for i in 0 1 2 3; do ( mkdir -p r$i; cp patroltest.exe r$i/; cd r$i; timeout 110 ./patroltest.exe --random "${1:-40}" $((${2:-1} + i * 10000)) 2>&1 | tail -6; [ $? = 0 ] || echo "timed out" ) & done; wait
