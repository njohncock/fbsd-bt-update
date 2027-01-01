#!/bin/sh
#-
# SPDX-License-Identifier: BSD-2-Clause
#
# Copyright (c) 2026 fbsd-bt-update contributors
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions
# are met:
# 1. Redistributions of source code must retain the above copyright
#    notice, this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright
#    notice, this list of conditions and the following disclaimer in the
#    documentation and/or other materials provided with the distribution.
#
# THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
# ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
# ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
# FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
# DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
# OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
# HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
# LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
# OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
# SUCH DAMAGE.
#
# Tests for tools/make-patches.sh, as an ordinary user, with no network
# (every base must already be in a clone: make-patches.sh -l): the
# patches in patches/ must be what the script writes now; each is applied
# to a clean copy of its base, with patch(1) and with git apply, and the
# result compared with freebsd/; then the running release's patch is
# applied to a copy of the whole kernel source in obj/source and the
# modules built there with make and the running kernel's options, as
# README.md's "Patching by hand" says, and compared with
# tools/build-modules.sh's (run first).
#
# usage: tools/tests/patches-test.sh
#

set -u

REPO=$(cd "$(dirname "$0")/../.." && pwd)
. "$REPO/tools/tests/lib.sh"
MP=$REPO/tools/make-patches.sh
PATCHES=$REPO/patches
PATHS="sys/netgraph/bluetooth sys/dev/hid/bthid.c sys/dev/hid/bthid.h
    sys/modules/netgraph/bluetooth sys/modules/hid/bthid
    share/man/man4/ng_hci.4 share/man/man4/ng_btsocket.4"
XPATHS="sys/dev/hid/xbox_btgp.c sys/modules/hid/xbox_btgp"
XP=$PATCHES/xbox_btgp.patch
PPATHS="sys/dev/hid/ps5dsense_bt.c sys/modules/hid/ps5dsense_bt"
PP=$PATCHES/ps5dsense_bt.patch
T=$(mktemp -d)
trap 'chmod -R u+w "$T" 2> /dev/null; rm -rf "$T"' EXIT

. "$REPO/tools/source.sh"
src_chosen "$REPO/obj/source" progs || { echo "$SRC_WHY"; exit 1; }
release=$(uname -r | sed 's/-.*//')
RELP=$PATCHES/bt-update-$release.patch

# same_as_ours dir [paths]: every path in dir as in freebsd/
same_as_ours() {
	for p in ${2:-$PATHS}; do
		[ -e "$1/$p" ] || continue
		diff -r "$REPO/freebsd/$p" "$1/$p" || return 1
	done
}

"$MP" -l > "$T/bases"
if grep -q ' -$' "$T/bases"; then
	echo "a base is in no clone: run tools/make-patches.sh first"
	exit 1
fi

echo "== writing"
check "a run into a scratch folder" env OUT="$T/new" "$MP"
for f in "$PATCHES"/*.patch; do
	check "$(basename "$f") is current" cmp "$f" "$T/new/$(basename "$f")"
done
check "no other patch written" sh -c \
    "[ \$(ls '$T/new' | wc -l) -eq \$(ls '$PATCHES'/*.patch | wc -l) ]"
check "a second run the same" sh -c "env OUT='$T/new2' '$MP' && \
    diff -r '$T/new' '$T/new2'"
check "no time stamps" sh -c "! grep -E '^(---|\+\+\+) .*	' '$PATCHES'/*.patch"

# base name dir: a clean copy of the base's files in dir
base() {
	"$MP" -x "$1" "$2"
}

while read -r name commit repo; do
	f=$(ls "$PATCHES"/bt-update-"$name"*.patch)
	echo "== $name, with patch(1)"
	base "$name" "$T/p-$name"
	check "patch -p1 --dry-run" sh -c "cd '$T/p-$name' && patch -p1 -V none -s --dry-run < '$f'"
	check "patch -p1" sh -c "cd '$T/p-$name' && patch -p1 -V none -s < '$f'"
	check "no .orig or .rej left" sh -c \
	    "[ -z \"\$(find '$T/p-$name' -name '*.orig' -o -name '*.rej')\" ]"
	check "the same as freebsd/" same_as_ours "$T/p-$name"
	echo "== $name, with git apply"
	base "$name" "$T/g-$name"
	check "git apply --check" sh -c "cd '$T/g-$name' && git apply --check '$f'"
	check "git apply" sh -c "cd '$T/g-$name' && git apply '$f'"
	check "the same as freebsd/" same_as_ours "$T/g-$name"
	check "applied twice: refused" sh -c \
	    "cd '$T/g-$name' && ! git apply --check '$f' 2> /dev/null"
	echo "== $name, then xbox_btgp.patch"
	check "patch -p1" sh -c "cd '$T/p-$name' && patch -p1 -V none -s < '$XP'"
	check "git apply" sh -c "cd '$T/g-$name' && git apply '$XP'"
	check "the same as freebsd/" same_as_ours "$T/g-$name" "$XPATHS"
	check "the rest untouched" same_as_ours "$T/g-$name"
	echo "== $name, then ps5dsense_bt.patch"
	check "patch -p1" sh -c "cd '$T/p-$name' && patch -p1 -V none -s < '$PP'"
	check "git apply" sh -c "cd '$T/g-$name' && git apply '$PP'"
	check "the same as freebsd/" same_as_ours "$T/g-$name" "$PPATHS"
	check "the rest untouched" same_as_ours "$T/g-$name"
done < "$T/bases"
for f in "$XP" "$PP"; do
	check "${f##*/}: new files only" sh -c \
	    "[ \$(grep -c '^--- /dev/null' '$f') -eq \$(grep -c '^+++ ' '$f') ]"
done

relcommit=$(awk -v r="$release" '$1 == r { print $2 }' "$T/bases")
case $relcommit in
"$(src_kernel_commit)"*) ;;
*)	echo "== build skipped: the running kernel is not $release's base"
	summary
	exit ;;
esac

# With the running kernel's options, as README.md's "Patching by hand"
# says and build-modules.sh does (F13): its KERNBUILDDIR, or the one it
# made with config(8)
KB=${KERNBUILDDIR:-$REPO/obj/kconf/build}
if [ ! -f "$KB/opt_global.h" ]; then
	echo "$KB has no opt_global.h: run tools/build-modules.sh first"
	summary
	exit 1
fi
echo "== building from a patched copy of the $release source"
mkdir -p "$T/src"
(cd "$BASE" && tar -cf - sys) | tar -xf - -C "$T/src"
# share/mk and the manual pages too, as a whole source tree has them:
# make finds share/mk by looking upward from where it runs, and it sets
# SRCTOP, by which bthid's Makefile finds bthid.c
mkdir -p "$T/src/share"
cp -Rp "$PMK" "$T/src/share/mk"
for p in share/man/man4/ng_hci.4 share/man/man4/ng_btsocket.4; do
	if [ -f "$BASE/$p" ]; then
		(cd "$BASE" && tar -cf - "$p") | tar -xf - -C "$T/src"
	else
		(cd "$T/p-$release" && tar -cf - "$p") | tar -xf - -C "$T/src"
	fi
done
check "patch -p1 on the whole tree" sh -c \
    "cd '$T/src' && patch -p1 -V none -s -N < '$RELP' && \
    patch -p1 -V none -s -N < '$XP' && \
    patch -p1 -V none -s -N < '$PP' && \
    [ -z \"\$(find . -name '*.orig' -o -name '*.rej')\" ]"
for m in sys/modules/netgraph/bluetooth sys/modules/hid/bthid \
    sys/modules/hid/xbox_btgp sys/modules/hid/ps5dsense_bt; do
	# No -m: make finds the tree's own share/mk, as it would in /usr/src
	check "make obj in $m" env MAKEOBJDIRPREFIX="$T/obj" \
	    make -C "$T/src/$m" obj
	check "make in $m" env MAKEOBJDIRPREFIX="$T/obj" \
	    make -C "$T/src/$m" -j "$(sysctl -n hw.ncpu)" KERNBUILDDIR="$KB"
done
check "built from the patched tree" sh -c \
    "readlink \$(find '$T/obj' -name machine -type l | head -1) | \
    grep -q '^$T/src/sys/'"
for k in ng_bluetooth ng_hci ng_l2cap ng_btsocket ng_ubt ubtbcmfw bthid \
    xbox_btgp ps5dsense_bt; do
	ko=$(find "$T/obj" -name "$k.ko" | head -1)
	check "$k.ko the same as build-modules.sh's" cmp "$ko" \
	    "$REPO/obj/modules/$k.ko"
done

# Base's Bluetooth headers keep their layouts and constants (ROADMAP 3.9)
echo "== base's interfaces"
check "layout-test.sh: structures and constants as in base" \
    "$REPO/tools/tests/layout-test.sh"

summary
