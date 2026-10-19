#!/usr/bin/env bash
# smoke_test.sh - end-to-end checks of the parent and child programs.
#
# Usage: bash tests/smoke_test.sh <path to parent> <path to child>
set -u

PARENT="$(realpath "${1:?usage: smoke_test.sh <parent> <child>}")"
CHILD="$(realpath "${2:?usage: smoke_test.sh <parent> <child>}")"
WORK="$(mktemp -d)"
PASS=0
FAIL=0

ok()  { PASS=$((PASS + 1)); printf '  ok   %s\n' "$1"; }
bad() { FAIL=$((FAIL + 1)); printf '  FAIL %s\n' "$1"; }
eq()  { if [ "$2" = "$3" ]; then ok "$1"; else bad "$1 (expected [$3], got [$2])"; fi; }

wait_for() {        # wait_for <file> <pattern> - up to 10 seconds
    for _ in $(seq 1 100); do
        grep -q "$2" "$1" && return 0
        sleep 0.1
    done
    return 1
}

cd "$WORK"

# 1. Basic scenario: two commands, session ends with the word exit.
printf 'results1.txt\n1 2 3\n10 20 30\nexit\n' | timeout 15 "$PARENT" > out1.txt 2> err1.txt
eq "1.1 exit code 0" "$?" "0"
eq "1.2 sums 6 and 60 are written to the file" "$(tr '\n' ' ' < results1.txt)" "6 60 "
eq "1.3 summary line BYE 66 2 is sent to the parent" "$(grep -c 'BYE 66 2' out1.txt)" "1"
eq "1.4 no child process is left" "$(pgrep -x child | wc -l)" "0"
PARENT_IDS="$(grep -c 'parent: pid=' err1.txt)"
CHILD_IDS="$(grep -c 'child: pid=' err1.txt)"
eq "1.5 both programs print pid and tid" "$PARENT_IDS$CHILD_IDS" "11"
READY_PID="$(grep -oE 'READY [0-9]+' out1.txt | head -1 | awk '{print $2}')"
CHILD_PID_LINE="$(grep -oE 'child: pid=[0-9]+' err1.txt | head -1 | cut -d= -f2)"
eq "1.6 the pid in READY equals the pid printed by the child" "$READY_PID" "$CHILD_PID_LINE"

# 2. Session ends by the end of input (Ctrl+D), without the exit command.
printf 'results2.txt\n5 5\n' | timeout 15 "$PARENT" > out2.txt 2> err2.txt
eq "2.1 exit code 0" "$?" "0"
eq "2.2 the sum 10 is written to the file" "$(tr -d '\n' < results2.txt)" "10"

# 3. Empty lines are ignored, the session continues.
printf 'results3.txt\n\n   \n1 1\nexit\n' | timeout 15 "$PARENT" > out3.txt 2> err3.txt
eq "3.1 exit code 0" "$?" "0"
eq "3.2 the file holds a single line" "$(wc -l < results3.txt)" "1"

# 4. A wrong token is rejected by the child, the session continues.
printf 'results4.txt\nabc\n2 2\nexit\n' | timeout 15 "$PARENT" > out4.txt 2> err4.txt
eq "4.1 exit code 0" "$?" "0"
eq "4.2 the parent receives ERR" "$(grep -c '^ERR' out4.txt)" "1"
eq "4.3 only the correct command reaches the file" "$(tr -d '\n' < results4.txt)" "4"

# 5. int limits: a number out of int is rejected, the sum itself does not
#    overflow (long long accumulator).
printf 'results5.txt\n2147483648\n2147483647 1\nexit\n' | timeout 15 "$PARENT" > out5.txt 2> err5.txt
eq "5.1 the number out of int is rejected" "$(grep -c '^ERR' out5.txt)" "1"
eq "5.2 the sum of the limit values is stored" "$(tr -d '\n' < results5.txt)" "2147483648"

# 6. A line longer than the buffer is refused by the parent itself.
{ printf 'results6.txt\n'; head -c 2000 /dev/zero | tr '\0' '7'; printf '\n9 9\nexit\n'; } |
    timeout 15 "$PARENT" > out6.txt 2> err6.txt
eq "6.1 the long line is refused by the parent" "$(grep -c 'too long' err6.txt)" "1"
eq "6.2 the next command is processed" "$(tr -d '\n' < results6.txt)" "18"

# 7. The result file cannot be created: the child reports FATAL, code 3.
printf '/nonexistent/results.txt\n1 1\n' | timeout 15 "$PARENT" > out7.txt 2> err7.txt
eq "7.1 the child exit code is returned by the parent" "$?" "3"
eq "7.2 the message FATAL 3 is received" "$(grep -c '^FATAL 3' out7.txt)" "1"

# 8. Load: 200 commands.
{ printf 'results8.txt\n'
  seq 1 200 | awk '{ printf "%d %d\n", $1, $1 }'
  printf 'exit\n'; } | timeout 30 "$PARENT" > out8.txt 2> err8.txt
eq "8.1 exit code 0" "$?" "0"
eq "8.2 the file holds 200 lines" "$(wc -l < results8.txt)" "200"
eq "8.3 the last sum is correct" "$(tail -1 results8.txt)" "400"

# 9. Broken pipe: the child is killed, the parent finishes by itself.
mkfifo input.fifo
{ printf 'results9.txt\n'; sleep 0.4; printf '1 2 3\n'; sleep 3; printf '4 5 6\n'; sleep 1; printf 'exit\n'; } > input.fifo &
FEEDER=$!
timeout 20 "$PARENT" < input.fifo > out9.txt 2> err9.txt &
JOB=$!
if wait_for out9.txt 'SUM 6 3'; then
    PARENT_PID="$(pgrep -P "$JOB" -x parent || true)"
    CHILD_PID="$(pgrep -P "$PARENT_PID" -x child || true)"
    kill -9 "$CHILD_PID" 2> /dev/null
    ok "9.1 the child was killed during the session"
else
    bad "9.1 the child did not answer the first command"
fi
wait "$JOB"
RC=$?
wait "$FEEDER" 2> /dev/null
rm -f input.fifo
[ "$RC" -ne 0 ] && [ "$RC" -ne 124 ] && ok "9.2 the parent detected the broken pipe and finished (code $RC)" ||
    bad "9.2 the parent did not finish after the broken pipe (code $RC)"
grep -q 'broken pipe' err9.txt && ok "9.3 the broken pipe is reported" || bad "9.3 no broken pipe report"
eq "9.4 the results written before the crash are kept" "$(tr -d '\n' < results9.txt)" "6"

# 10. The parent is killed: the child finishes by EOF, the data is on disk.
mkfifo input.fifo
{ printf 'results10.txt\n'; sleep 0.4; printf '4 4\n'; sleep 5; printf 'exit\n'; } > input.fifo &
FEEDER=$!
timeout 20 "$PARENT" < input.fifo > out10.txt 2> err10.txt &
JOB=$!
if wait_for out10.txt 'SUM 8 2'; then
    PARENT_PID="$(pgrep -P "$JOB" -x parent || true)"
    CHILD_PID="$(pgrep -P "$PARENT_PID" -x child || true)"
    kill -9 "$PARENT_PID" 2> /dev/null
    ok "10.0 the child answered the first command"
else
    bad "10.0 the child did not answer: [$(tr '\n' '|' < out10.txt)]"
fi
wait "$JOB" 2> /dev/null
wait "$FEEDER" 2> /dev/null
rm -f input.fifo
GONE=1
for _ in $(seq 1 100); do kill -0 "$CHILD_PID" 2> /dev/null || { GONE=0; break; }; sleep 0.1; done
[ "$GONE" -eq 0 ] && ok "10.1 the child finished by itself after the parent died" ||
    bad "10.1 the child is still running"
eq "10.2 the data is written to the file" "$(tr -d '\n' < results10.txt)" "8"

# 11. Ctrl+C (SIGINT): the parent finishes the session with code 130
#     and does not leave the child behind.
mkfifo input.fifo
{ printf 'results11.txt\n'; sleep 0.4; printf '3 3\n'; sleep 5; printf 'exit\n'; } > input.fifo &
FEEDER=$!
timeout 20 "$PARENT" < input.fifo > out11.txt 2> err11.txt &
JOB=$!
if wait_for out11.txt 'SUM 6 2'; then
    PARENT_PID="$(pgrep -P "$JOB" -x parent || true)"
    kill -INT "$PARENT_PID" 2> /dev/null
    ok "11.1 SIGINT is delivered to the parent"
else
    bad "11.1 the child did not answer the first command"
fi
wait "$JOB"
RC=$?
wait "$FEEDER" 2> /dev/null
rm -f input.fifo
eq "11.2 the parent finishes with code 130" "$RC" "130"
eq "11.3 no processes are left" "$(pgrep -x child | wc -l)" "0"
eq "11.4 the data collected before Ctrl+C is on disk" "$(tr -d '\n' < results11.txt)" "6"

echo
echo "TOTAL: passed $PASS, failed $FAIL"
cd /
rm -rf "$WORK"
[ "$FAIL" -eq 0 ]
