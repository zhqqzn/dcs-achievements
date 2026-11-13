#!/bin/sh
# Build-time profile matrix: shared config rejects invalid combinations.
set -eu

: "${CC:=cc}"
: "${HOST_CFLAGS:=-std=c11 -O2 -Wall -Wextra}"
: "${TASK2_TEST_BIN:=build/test-task2-profile}"

check_valid() {
    expected=$1
    shift
    # HOST_CFLAGS deliberately splits into compiler command-line arguments.
    $CC $HOST_CFLAGS -DTASK2_PERIODIC_ONLY=1 "$@" \
        -I src tools/task2_profile.c -o "$TASK2_TEST_BIN"
    actual=$("$TASK2_TEST_BIN")
    if [ "$actual" != "$expected" ]; then
        printf 'FAIL: profile expected %s, got %s\n' "$expected" "$actual" >&2
        return 1
    fi
    printf 'PASS: %s\n' "$expected"
}

check_invalid() {
    if $CC $HOST_CFLAGS -DTASK2_PERIODIC_ONLY=1 "$@" \
        -I src tools/task2_profile.c -o "$TASK2_TEST_BIN" > build/task2-invalid.log 2>&1; then
        printf 'FAIL: invalid profile was accepted: %s\n' "$*" >&2
        return 1
    fi
    printf 'PASS: invalid profile rejected: %s\n' "$*"
}

check_valid '--t1 1024 --t2 1024 --phi 512 --max-byte-gap 128' \
    -DTIMER1_INTERVAL=1024 -DTIMER2_INTERVAL=1024
check_valid '--t1 304 --t2 304 --phi 152 --max-byte-gap 68' \
    -DTASK2_UART_SYNC=1 -DTASK2_UART_U2X=0 \
    -DTIMER1_INTERVAL=304 -DTIMER2_INTERVAL=304
check_valid '--t1 1984 --t2 1984 --phi 992 --max-byte-gap 208' \
    -DTASK2_UART_U2X=0 -DTIMER1_INTERVAL=1984 -DTIMER2_INTERVAL=1984
check_valid '--t1 20480 --t2 20480 --phi 8192 --max-byte-gap 1408' \
    -DTASK2_UART_UBRR=16 -DTASK2_TIMER2_PRESCALER=128 \
    -DTIMER1_INTERVAL=20480 -DTIMER2_INTERVAL=20480

check_invalid -DTASK2_UART_SYNC=1 -DTASK2_UART_U2X=1 \
    -DTIMER1_INTERVAL=1024 -DTIMER2_INTERVAL=1024
check_invalid -DTASK2_UART_SYNC=1 -DTASK2_UART_U2X=0 \
    -DTIMER1_INTERVAL=256 -DTIMER2_INTERVAL=256
check_invalid -DTASK2_TIMER2_PRESCALER=7 \
    -DTIMER1_INTERVAL=1024 -DTIMER2_INTERVAL=1024
check_invalid -DTIMER1_INTERVAL=1024 -DTIMER2_INTERVAL=2048
check_invalid -DTASK2_UART_UCPOL=1 \
    -DTIMER1_INTERVAL=1024 -DTIMER2_INTERVAL=1024
