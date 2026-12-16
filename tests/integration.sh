#!/bin/sh
set -eu

actual=$(./shell <<'INPUT'
export TEST_VAR="hello world"
printf '<%s>\n' "$TEST_VAR" '$TEST_VAR' a\ b ""
cd /tmp
pwd
/bin/sh -c 'echo "$TEST_VAR"'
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
echo "integration: OK"
