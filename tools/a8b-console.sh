#!/bin/sh
#
# Task A8b: bthid's tests on the GENERIC-DEBUG kernel (WITNESS,
# INVARIANTS), run by the owner at the console in single-user mode
# (docs/log.md D62; docs/testing.md, section 7).  Everything it prints is
# also saved in /var/tmp/a8b-<time>.log for the next normal boot.
#
#	sh /home/nathan/fbsd/fbsd-bt-update/tools/a8b-console.sh [rounds]
#
# Boot: choose kernel.btdebug in the boot menu, then single user.  At
# "Enter full pathname of shell", press Enter.  Then type the line above.
# When it says it is done, type: reboot
#
# If the screen stops at a "db>" prompt, the kernel found a fault.  Type
# bt and press Enter, take a photo of the screen, then type reset.  The
# next boot is the normal kernel.

set -u

REPO=$(cd "$(dirname "$0")/.." && pwd)
ROUNDS=${1:-5}
STAMP=$(date +%Y%m%d-%H%M%S)
LOG=/var/tmp/a8b-$STAMP.log
T=$REPO/obj/tests
FAILED=0

say() {
	echo "$*" | tee -a "$LOG"
}

# Runs a test program, keeping its output; counts a failure.
run() {
	"$@" >> "$LOG" 2>&1
	rc=$?
	if [ $rc -eq 0 ]; then
		say "  ok    $*"
	else
		say "  FAIL  $* (exit $rc; see the log)"
		FAILED=$((FAILED + 1))
	fi
}

[ "$(id -u)" -eq 0 ] || { echo "a8b: run as root"; exit 1; }

# Single-user mode starts with / read-only.
if ! touch /var/tmp/.a8b-write 2>/dev/null; then
	echo "a8b: checking and mounting / for writing"
	fsck -p / || { echo "a8b: fsck failed; stop here and reboot"; exit 1; }
	mount -u -o rw / || { echo "a8b: mount failed; stop here and reboot"; exit 1; }
fi
rm -f /var/tmp/.a8b-write

say "a8b: started $STAMP, $ROUNDS rounds"
say "kernel: $(sysctl -n kern.bootfile), ident $(sysctl -n kern.ident)"
case "$(sysctl -n kern.ident)" in
GENERIC-DEBUG) ;;
*)	say "a8b: this is not the GENERIC-DEBUG kernel; stopping"
	exit 1 ;;
esac
# As root, git refuses a repository owned by another user unless it is
# marked safe; -c marks it for this one command and changes no file.
say "commit: $(git -c safe.directory="$REPO" -C "$REPO" \
    rev-parse --short=12 HEAD 2>&1)"
say "bthid.ko: $(sha256 -q "$REPO/obj/debug/bthid.ko")"
say "kern.evdev.rcpt_mask: $(sysctl -n kern.evdev.rcpt_mask)"

# devd does not run in single-user mode: load the drivers the tests use.
for m in hms hmt hconf hidmap hgame hidraw; do
	kldload -n "$m" >> "$LOG" 2>&1 || say "a8b: kldload $m failed"
done
kldload "$REPO/obj/debug/bthid.ko" >> "$LOG" 2>&1 ||
    { say "a8b: kldload bthid failed; stopping"; exit 1; }
kldstat >> "$LOG"

say "first runs:"
run "$T/bthid_info"
run "$T/bthid_fake"
run "$T/bthid_stress"
# The kernel's message buffer wraps during the rounds: keep it now too.
{ echo "==== dmesg -a after the first runs"; dmesg -a; } >> "$LOG" 2>&1

say "$ROUNDS rounds of bthid_stress -r 200 and bthid_fake:"
i=1
while [ $i -le "$ROUNDS" ]; do
	run "$T/bthid_stress" -r 200
	run "$T/bthid_fake"
	i=$((i + 1))
done

say "bthid memory in use (vmstat -m):"
vmstat -m | grep -E "^ *bthid" | tee -a "$LOG"
kldunload bthid >> "$LOG" 2>&1 && say "  ok    kldunload bthid" ||
    { say "  FAIL  kldunload bthid"; FAILED=$((FAILED + 1)); }

# What WITNESS and INVARIANTS saw.
{
	echo "==== sysctl debug.witness.badstacks"
	sysctl -n debug.witness.badstacks 2>&1
	echo "==== dmesg -a"
	dmesg -a
} >> "$LOG" 2>&1
n=$(grep -c -i -E "lock order reversal|panic:|KASSERT|sleeping thread|sleeping with" "$LOG")
say "kernel messages about locks or faults: $n (details in the log)"
say "WITNESS: $(sysctl -n debug.witness.badstacks 2>/dev/null | grep -c -i "lock order reversal") lock order reversals recorded, $(sysctl -n debug.witness.badstacks 2>/dev/null | grep -c -i bthid) lines naming bthid"

say ""
if [ $FAILED -eq 0 ]; then
	say "a8b: done, every run passed."
else
	say "a8b: done, $FAILED runs failed."
fi
say "log: $LOG"
say "Now type: reboot"
sync
