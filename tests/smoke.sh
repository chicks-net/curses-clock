#!/usr/bin/env bash
# Smoke tests for cclock. There is no test suite, so each of these is a short
# run of the real program, checked on how it exits and what it prints. Run it
# from the repository root after `make`:
#
#     ./tests/smoke.sh
#
# With a coverage build (see .github/workflows/codecov.yml) these same runs
# are what Codecov measures, so nothing here may kill cclock: a process that
# dies from a signal never writes its gcov counters.

set -euo pipefail

cd "$(dirname "$0")/.."

[[ -x cclock ]] || {
    echo "no ./cclock here: run make first" >&2
    exit 1
}

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
log="$work/output.log" # what the last run printed
status=0               # how the last run exited

# keep the runs away from the real user config and state directories
export XDG_CONFIG_HOME="$work/config"
export XDG_STATE_HOME="$work/state"

fail() {
    echo "FAIL: $1" >&2
    if [[ -e "$log" ]]; then
        sed 's/^/  | /' "$log" | tail -20 >&2
    fi
    exit 1
}

# run COMMAND quietly, leaving its exit status in $status and its output in $log
run() {
    status=0
    "$@" >"$log" 2>&1 || status=$?
}

# expect STATUS COMMAND...: fail unless COMMAND exits with STATUS
expect() {
    local want="$1"
    shift
    run "$@"
    [[ "$status" -eq "$want" ]] || fail "'$*' exited $status, expected $want"
}

# says TEXT: fail unless the last run's output contains TEXT
says() {
    grep -a -q -- "$1" "$log" || fail "the last run did not print '$1'"
}

# watchdog COMMAND...: kill COMMAND if it is still running after 20 seconds.
# timeout(1) does that where it exists (macOS only has it with coreutils
# installed); without it COMMAND simply runs.
watchdog() {
    if command -v timeout >/dev/null; then
        timeout 20 "$@"
    else
        "$@"
    fi
}

# in_pty COMMAND: run a shell command inside a pseudo-terminal, which curses
# needs since a CI runner has no tty to draw on. script(1) provides one. The q
# on its stdin is the keypress that quits the clock once it has drawn a frame,
# and the watchdog catches a clock that never reads it. The two script(1)s
# disagree on how the command is passed.
in_pty() {
    if [[ "$(uname)" == Darwin ]]; then
        printf 'q' | TERM=xterm watchdog script -q /dev/null sh -c "$1"
    else
        printf 'q' | TERM=xterm watchdog script -qec "$1" /dev/null
    fi
}

# clock COLS ROWS WHAT: draw the clock in a COLSxROWS terminal and check that
# it quits on the keypress, rather than being put out of its misery
clock() {
    expect 0 in_pty "stty cols $1 rows $2; ./cclock"
    says 'exiting because the user hit a key'
    echo "ok: the clock draws and quits on a keypress ($3, $1x$2)"
}

# config JSON: make JSON the user config for the runs that follow
config() {
    mkdir -p "$XDG_CONFIG_HOME/curses-clock"
    printf '%s\n' "$1" >"$XDG_CONFIG_HOME/curses-clock/config.json"
}

# the clock on the built-in defaults: big digits when the window has room for
# them, plain text when it doesn't
clock 220 60 "big digits, built-in defaults"
clock 80 24 "plain text, built-in defaults"

# a terminal without colors is refused rather than drawn wrongly
expect 64 in_pty 'TERM=vt100 ./cclock'
says 'no colors, no clock!'
echo "ok: a colorless terminal is refused"

# every bundled font, each one picked (see fonts/README.md) to exercise a PSF
# parser path, except the font that is deliberately too wide to draw
for font in fonts/*.psf.gz fonts/*.psfu; do
    config "{\"font\": \"$font\"}"
    if [[ "$font" == fonts/spleen-32x64.psfu ]]; then
        expect 7 ./cclock
        says 'bytes_row=4 > 2'
    else
        clock 220 60 "$font"
    fi
done

# a config that is there but broken is an error, not silently ignored
config '{'
expect 1 ./cclock
says 'unable to parse config'
config '[]'
expect 1 ./cclock
says 'must be a JSON object'
config '{"font": "no-such-font.psfu"}'
expect 1 ./cclock
says 'unable to find font no-such-font.psfu'
echo "ok: broken configs are refused"

# a setting of the wrong type falls back to its default, and an unknown
# timezone is skipped, each with a word to the user
config '{"font": 5, "timezones": ["Mars/Olympus", "UTC"]}'
clock 220 60 "a mistyped setting and an unknown timezone"
says 'config setting "font" should be a string'
says 'unknown timezone "Mars/Olympus", skipping'

# the opt-in debug log lands in the XDG state directory (only the big digits
# are traced, so this needs a window with room for them)
CCLOCK_DEBUG=1 clock 220 60 "the debug log"
[[ -s "$XDG_STATE_HOME/curses-clock/curses_clock.log" ]] || fail "CCLOCK_DEBUG=1 wrote no debug log"

# the command line: help, the errors, and writing out the default config.
# The runs above left a config in place; start over without one.
rm -rf "$XDG_CONFIG_HOME"
expect 0 ./cclock --help
expect 1 ./cclock --bogus
expect 1 ./cclock unexpected
expect 1 ./cclock --force                 # only meaningful with --write-config
expect 0 ./cclock --write-config
expect 1 ./cclock --write-config          # won't clobber what it just wrote
expect 0 ./cclock --write-config --force # unless told to
echo "ok: command line"

# the clock on the config --write-config just wrote
clock 80 24 "a config written by --write-config"

echo "ok: all smoke tests passed"
