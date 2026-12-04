#!/usr/bin/env bash
set -euo pipefail

MSH="${1:-./build/debug/msh}"
TMPDIR_TEST="$(mktemp -d)"
trap 'rm -rf "$TMPDIR_TEST"' EXIT

assert_eq() {
    local expected="$1"
    local actual="$2"
    local label="$3"
    if [[ "$expected" != "$actual" ]]; then
        echo "FAIL [$label]: expected '$expected', got '$actual'" >&2
        exit 1
    fi
}

# Basic echo, quoting, and variables
out="$("$MSH" -c 'export GREETING="hi there"; echo "$GREETING" '\''$GREETING'\''')"
assert_eq 'hi there $GREETING' "$out" "quoting and export"

# Pipelines
out="$("$MSH" -c 'printf "b\na\nc\n" | sort | head -n 2 | tr "\n" ","')"
assert_eq 'a,b,' "$out" "multi-stage pipeline"

# Redirections (<, >, >>, 2>, 2>&1)
"$MSH" -c "echo line1 > $TMPDIR_TEST/out.txt; echo line2 >> $TMPDIR_TEST/out.txt"
out="$(cat "$TMPDIR_TEST/out.txt" | tr '\n' ' ')"
assert_eq 'line1 line2 ' "$out" "truncate and append redirection"

out="$("$MSH" -c "cat < $TMPDIR_TEST/out.txt | wc -l" | tr -d ' ')"
assert_eq '2' "$out" "input redirection"

"$MSH" -c "ls $TMPDIR_TEST/does_not_exist 2> $TMPDIR_TEST/err.txt" || true
if ! grep -q "does_not_exist" "$TMPDIR_TEST/err.txt"; then
    echo "FAIL [2> redirection]: stderr not captured" >&2
    exit 1
fi

out="$("$MSH" -c "ls $TMPDIR_TEST/does_not_exist 2>&1" || true)"
if [[ "$out" != *"does_not_exist"* ]]; then
    echo "FAIL [2>&1 redirection]: stderr not merged to stdout" >&2
    exit 1
fi

# Short-circuit && and || and $?
out="$("$MSH" -c 'false && echo no || echo yes; false; echo $?')"
assert_eq $'yes\n1' "$out" "&&/|| and \$?"

# Builtins: cd, pwd, type
out="$("$MSH" -c "cd $TMPDIR_TEST && pwd && cd - >/dev/null && type echo")"
if [[ "$out" != *"$TMPDIR_TEST"* ]] || [[ "$out" != *"echo is a shell builtin"* ]]; then
    echo "FAIL [builtins cd/pwd/type]: unexpected output '$out'" >&2
    exit 1
fi

# Globbing
touch "$TMPDIR_TEST/alpha.txt" "$TMPDIR_TEST/beta.txt"
out="$("$MSH" -c "cd $TMPDIR_TEST && echo *.txt")"
assert_eq 'alpha.txt beta.txt' "$out" "glob expansion"

# Script file execution
cat > "$TMPDIR_TEST/script.sh" <<'EOF'
# comment line
export VAL=99
echo "val=$VAL"
exit 42
echo "should not run"
EOF

set +e
out="$("$MSH" "$TMPDIR_TEST/script.sh")"
rc=$?
set -e
assert_eq 'val=99' "$out" "script execution output"
assert_eq '42' "$rc" "script exit code"

echo "All integration tests passed."