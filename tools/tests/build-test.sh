#!/bin/sh
#
# SPDX-License-Identifier: BSD-2-Clause
#
# Tests for where tools/build-modules.sh takes the kernel's options from
# (task F13): a KERNBUILDDIR given and checked, else kern.conftxt through
# config(8) into obj/kconf, else the modules refused with status 3 while
# build.sh still builds the programs.  kern.conftxt is faked with
# CONFTXT.  Builds the modules several times in obj/, then once more as
# tools/build.sh would, so obj/ is left as a normal build leaves it.
# Needs the source tools/get-source.sh chose; only reads the system.
#
# usage: tools/tests/build-test.sh
#

set -u

REPO=$(cd "$(dirname "$0")/../.." && pwd)
. "$REPO/tools/tests/lib.sh"
BM=$REPO/tools/build-modules.sh
OBJ=$REPO/obj
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

[ "$(id -u)" -ne 0 ] || { echo "run as an ordinary user"; exit 1; }
. "$REPO/tools/source.sh"
src_chosen "$OBJ/source" || { echo "$SRC_WHY (run tools/build.sh first)"; exit 1; }
if ! sysctl -n kern.conftxt > "$T/conftxt" 2> /dev/null || [ ! -s "$T/conftxt" ]; then
	echo "this kernel has no kern.conftxt; the tests fake it from it"
	exit 1
fi

echo "== kern.conftxt"
expect "the running kernel's: built with its options" 0 \
    "^options: kern.conftxt" env -u KERNBUILDDIR "$BM"
check "opt_global.h made by config" test -s "$OBJ/kconf/build/opt_global.h"
expect "the modules built with it" 0 "kconf/build/opt_global.h" \
    grep -m1 -o -- "-include [^ ]*opt_global.h" "$OBJ/build.log"
expect "KERNEL written" 0 . cat "$OBJ/modules/KERNEL"

# The same configuration with INVARIANTS added, as 16-CURRENT's GENERIC
# has it (K514): it reaches opt_global.h.
grep -v 'INVARIANT' "$T/conftxt" > "$T/conf-inv"
printf 'options\tINVARIANTS\noptions\tINVARIANT_SUPPORT\n' >> "$T/conf-inv"
expect "INVARIANTS added: built" 0 "^options: kern.conftxt" \
    env -u KERNBUILDDIR CONFTXT="$T/conf-inv" "$BM"
expect "and in opt_global.h" 0 "^#define INVARIANTS 1\$" \
    cat "$OBJ/kconf/build/opt_global.h"
grep -v 'INVARIANT' "$T/conftxt" > "$T/conf-noinv"
expect "INVARIANTS taken out: built" 0 "^options: kern.conftxt" \
    env -u KERNBUILDDIR CONFTXT="$T/conf-noinv" "$BM"
expect_not "and not in opt_global.h" "INVARIANTS" \
    cat "$OBJ/kconf/build/opt_global.h"

echo "== no kern.conftxt"
expect "refused, status 3, saying why" 3 "INCLUDE_CONFIG_FILE" \
    env -u KERNBUILDDIR CONFTXT=none "$BM"
check "no obj/modules left" test ! -e "$OBJ/modules"
check "the test programs still built" test -x "$OBJ/tests/bthid_info"
expect "build.sh: programs built, then fails" 1 "the programs are built, but not the kernel modules" \
    env -u KERNBUILDDIR CONFTXT=none "$REPO/tools/build.sh"
check "and bluetoothd is there" test -x \
    "$OBJ/prog$REPO/freebsd/$(uname -m).$(uname -p)/usr.sbin/bluetooth/bluetoothd/bluetoothd"

echo "== KERNBUILDDIR"
expect "not a folder: refused" 3 "is not a folder" \
    env KERNBUILDDIR="$T/none" "$BM"
mkdir -p "$T/kb-empty"
expect "no opt_global.h: refused" 3 "has no opt_global.h" \
    env KERNBUILDDIR="$T/kb-empty" "$BM"
# A build directory of config's making, as a user's would be after
# config, with a kernel file that is or is not the running kernel's.
mkdir -p "$T/kb"
(cd "$BASE/sys/$(uname -m)/conf" && config -d "$T/kb" "$T/conftxt") > /dev/null 2>&1
echo "another kernel" > "$T/kb/kernel"
expect "another kernel's: refused" 3 "is not the build directory of the running kernel" \
    env KERNBUILDDIR="$T/kb" "$BM"
{ echo "stand-in kernel"; sysctl -n kern.version; } > "$T/kb/kernel"
expect "the running kernel's: used" 0 "^options: .*/kb \\(KERNBUILDDIR\\)" \
    env KERNBUILDDIR="$T/kb" "$BM"
expect "the modules built with it" 0 "/kb/opt_global.h" \
    grep -m1 -o -- "-include [^ ]*opt_global.h" "$OBJ/build.log"

echo "== obj/ as a normal build leaves it"
check "build.sh" env -u KERNBUILDDIR "$REPO/tools/build.sh"

summary
