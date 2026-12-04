#!/bin/sh
# CLI smoke test: build, stats, search, verify, and error handling with exit codes.
set -u
B=${B:-./bin/fastbest}; T=$(mktemp -d); fail=0
printf 'alpha beta\ngamma delta\nbeta alpha\nepsilon\n' > $T/data.txt
printf 'alpha(.*)beta\ngamma\n' > $T/train.txt
printf 'alpha\nbeta(.+)alpha\n(?i)GAMMA\n.*\n' > $T/q.txt
check() { if [ "$1" != "$2" ]; then echo "FAIL: $3 (got $1, expected $2)"; fail=1; fi; }
$B build --data $T/data.txt --train $T/train.txt -o $T/i.fbi --c 0.5 --budget 100 > /dev/null; check $? 0 "build"
$B stats --index $T/i.fbi > /dev/null; check $? 0 "stats"
$B verify --data $T/data.txt --index $T/i.fbi --queries $T/q.txt > /dev/null; check $? 0 "verify"
n=$($B search --data $T/data.txt --index $T/i.fbi --regex 'alpha' --print | wc -l); check "$n" 2 "search --print"
$B search --data $T/data.txt --index $T/i.fbi --regex '(bad' > /dev/null 2>&1; check $? 2 "invalid regex exit code"
printf 'other\n' > $T/other.txt
$B search --data $T/other.txt --index $T/i.fbi --regex 'x' > /dev/null 2>&1; check $? 2 "index/data mismatch exit code"
$B build --data $T/data.txt --train $T/train.txt -o $T/j.fbi --c 7 > /dev/null 2>&1; check $? 1 "bad parameter exit code"
$B build --data $T/missing.txt --train $T/train.txt -o $T/j.fbi > /dev/null 2>&1; check $? 2 "missing file exit code"
$B frobnicate > /dev/null 2>&1; check $? 1 "unknown command exit code"
rm -rf $T
[ $fail = 0 ] && echo "cli: all checks passed"; exit $fail
