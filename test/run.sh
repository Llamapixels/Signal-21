#!/bin/sh
# Builds everything and runs every test, each in its own process and folder; stops at the first build error.
# SEED=5 run.sh  with another run of the dice
# run.sh --shots  also writes the pictures' data to build/Release/shots
cd "$(dirname "$0")/.." || exit 1
cmake=$(command -v cmake || echo "/c/Program Files/CMake/bin/cmake.exe")
out=$("$cmake" --build build --config Release --parallel -- -nologo -v:m 2>&1) || { echo "$out" | grep -E "error|warning" | sort -u; echo "BUILD FAILED"; exit 1; }
echo "$out" | grep -E "warning" | sort -u
cd build/Release || exit 1
mkdir -p shots
for t in ${TESTS:-lines taps room places badge work chatter peace menu size station garage arrest chase fight trouble transport kinds stops units air block partner detective crew hostage street dog lake stop2}; do (
    mkdir -p "t_$t"; cp patroltest.exe "t_$t/"; cd "t_$t" || exit; timeout 100 ./patroltest.exe --only "$t" --seed "${SEED:-1}" "$@" > out.txt 2>&1; code=$?
    [ $code = 0 ] || echo "$t: exit code $code" >> out.txt
    cp shots/*.json ../shots/ 2>/dev/null ) & done; wait
for t in ${TESTS:-lines taps room places badge work chatter peace menu size station garage arrest chase fight trouble transport kinds stops units air block partner detective crew hostage street dog lake stop2}; do grep -v "^natives\|^0 failures" "t_$t/out.txt" | head -${LINES_EACH:-14}; done
cat t_*/out.txt | grep "^natives" | tr ' ' '\n' | sort -u | tr '\n' ' ' | cut -c1-1800; echo
