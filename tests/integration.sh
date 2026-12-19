#!/bin/sh
set -eu

actual=$(./shell <<'INPUT'
export TEST_VAR="hello world"
printf '<%s>\n' "$TEST_VAR" '$TEST_VAR' a\ b ""
cd /tmp
pwd
/bin/sh -c 'sleep 1; echo "$TEST_VAR"'
no_such_command_for_test
echo $?
echo "unfinished
echo $?
exit 0
INPUT
)
expected=$(cat <<'OUTPUT'
<hello world>
<$TEST_VAR>
<a b>
<>
/tmp
hello world
127
2
OUTPUT
)
if [ "$actual" != "$expected" ]; then
    printf 'Unexpected output:\n%s\n' "$actual" >&2
    exit 1
fi

code=0
printf 'exit 37\necho unreachable\n' | ./shell || code=$?
test "$code" -eq 37
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export TEST_DIR="$tmp"
actual=$(./shell <<'INPUT'
cd "$TEST_DIR"; export A=ok; echo "$A"
printf 'old' >data; printf 'a\n' >data; echo b >>data
cat <data | tr a-z A-Z | cat >result; cat result
pwd >here; cat here
false && echo wrong || echo recovered
true || echo wrong && echo next
false | true; echo $?
true | false; echo $?
cd / | cat; pwd
echo x >saved | cat; cat saved
cat <missing || echo fallback
pwd >first >missing-dir/file || echo restored
yes x | head -n 100000 | wc -l | tr -d ' '
echo background >marker & echo foreground
exit 0; echo wrong
INPUT
)
expected="ok
A
B
$tmp
recovered
next
0
1
$tmp
x
fallback
restored
100000
foreground"
if [ "$actual" != "$expected" ]; then
    printf 'Unexpected command output:\n%s\n' "$actual" >&2
    exit 1
fi
test "$(cat "$tmp/marker")" = background
test -f "$tmp/first"
mkfifo "$tmp/in"
actual=$(./shell <<'INPUT'
cd "$TEST_DIR"
cat <in | cat &
jobs
sh -c 'sleep 1; echo ready >in' &
fg %1
echo $?
sh -c 'kill -STOP $$; read x <in; exit 23'
jobs
bg 3
sh -c 'sleep 1; echo next >in' &
fg 3
echo $?
fg %999 || echo missing
exit 0
INPUT
)
printf '%s\n' "$actual" | grep -q '^\[1\] Running [0-9]* cat$'
printf '%s\n' "$actual" | grep -q '^\[3\] Stopped [0-9]* sh$'
test "$(printf '%s\n' "$actual" | tail -n 2)" = "23
missing"
echo "integration: OK"
