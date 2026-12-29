#!/bin/sh
#
# Builds FreeBSD's GENERIC-DEBUG kernel (WITNESS, INVARIANTS; PROVENANCE
# K52) and all its modules from the clean releng/15.1 clone, then bthid.ko
# against it, so that bthid's own assertions are compiled in.  Everything
# goes under obj/debug; nothing is installed.  Run as an ordinary user.
# Task A8b, docs/testing.md section 7, docs/log.md D62.
#
#	tools/build-debug.sh
#
# Afterwards (root, asked for first): make -C obj/debug/kernel install
# KODIR=/boot/kernel.btdebug, then copy obj/debug/bthid.ko beside the
# tests.

set -eu

REPO=$(cd "$(dirname "$0")/.." && pwd)
BASE=${BASE:-$(cd "$REPO/.." && pwd)/freebsd-src-15.1}
OBJ=$REPO/obj
DBG=$OBJ/debug
KB=$DBG/kernel
LOG=$DBG/build.log
NCPU=$(sysctl -n hw.ncpu)

die() {
	echo "build-debug: $*" >&2
	exit 1
}

[ "$(id -u)" -ne 0 ] || die "run as an ordinary user, not root"
[ -f "$BASE/sys/amd64/conf/GENERIC-DEBUG" ] || die "no FreeBSD source at $BASE"
[ -z "$(git -C "$BASE" status --porcelain)" ] ||
    die "$BASE has changes; it must be a clean copy"

# The tree with bthid grafted in, and the normal modules, come first.
BASE="$BASE" "$REPO/tools/build-modules.sh" > /dev/null

rm -rf "$DBG"
mkdir -p "$DBG"
echo "base: $BASE at $(git -C "$BASE" rev-parse --short=12 HEAD)" > "$LOG"

# config(8) writes only into the build directory given with -d.
(cd "$BASE/sys/amd64/conf" && config -d "$KB" GENERIC-DEBUG) >> "$LOG" 2>&1 ||
    die "config failed: see $LOG"

# The kernel, then its modules (kern.post.mk puts their objects under
# the build directory).
make -C "$KB" -m "$BASE/share/mk" -j "$NCPU" all >> "$LOG" 2>&1 ||
    die "kernel build failed: see $LOG"

# bthid.ko against the debug kernel's options (opt_global.h).
mpath=$(find "$BASE/sys/" -name '*_if.m' | tr '\n' ' ')
for target in obj all; do
	env MAKEOBJDIRPREFIX="$DBG/bthid" make -C "$OBJ/ktree/sys/modules/hid/bthid" \
	    -m "$BASE/share/mk" -j "$NCPU" SRCTOP="$OBJ/ktree" \
	    SYSDIR="$OBJ/ktree/sys" KERNBUILDDIR="$KB" __MPATH="$mpath" \
	    "$target" >> "$LOG" 2>&1 ||
	    die "bthid make $target failed: see $LOG"
done
find "$DBG/bthid" -name bthid.ko -exec cp {} "$DBG/bthid.ko" \;
[ -f "$DBG/bthid.ko" ] || die "no bthid.ko was built"

# The source must not have been written to.
[ -z "$(git -C "$BASE" status --porcelain)" ] ||
    die "the build wrote into $BASE"
[ -z "$(git -C "$REPO" status --porcelain freebsd)" ] ||
    die "the build wrote into freebsd/"

echo "kernel: $KB/kernel"
echo "modules: $(find "$KB/modules" -name '*.ko' | wc -l | tr -d ' ')"
echo "bthid.ko: $DBG/bthid.ko"
echo "compiler warnings: $(grep -c 'warning:' "$LOG" || true) (see $LOG)"
