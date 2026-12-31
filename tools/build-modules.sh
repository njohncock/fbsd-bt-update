#!/bin/sh
#-
# SPDX-License-Identifier: BSD-2-Clause
#
# Copyright (c) 2026 The fbsd-ble authors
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
# Build this repository's Bluetooth kernel modules against the source of
# the running kernel.  Installs nothing, and never runs as root.
#
# usage: tools/build-modules.sh
#
# The base is exactly the source the running kernel was built from,
# unchanged: the tree tools/get-source.sh chose (obj/source), or BASE if
# it is set.  It is checked before each build by tools/source.sh: a git
# checkout at the kernel's commit with no changes, or the source from the
# kernel's own pkgbase package with no file changed (docs/log.md D49,
# D404).  The build stops if it fails, unless get-source.sh -F chose it.
#
# The modules are compiled in a tree of links that is BASE everywhere
# except the directories and files this repository holds, which point at
# freebsd/.  Method adapted from fbsd-ble's tools/local-install.sh
# (PROVENANCE S2).
#
# The modules are built with the running kernel's options (task F13): its
# opt_*.h, from a kernel build directory given as KERNBUILDDIR, checked to
# be the running kernel's; or else made by config(8) from kern.conftxt in
# obj/kconf, compiling no kernel.  Without either, kmod.mk would give them
# only SMP and VIMAGE (sys/conf/config.mk), and on a kernel with
# INVARIANTS they do not load (docs/log.md K514).  With neither there, the
# modules are refused: the tree and the test programs are still made, and
# the script ends with status 3, which build.sh tells from a failure.
#
# Environment: KERNBUILDDIR, as above; for tests, CONFTXT, a file read in
# place of kern.conftxt ("none": as if the kernel had none).
#
# Output: obj/modules/*.ko, obj/modules/KERNEL (the version string of the
# kernel they are for, as src_kernel_version gives it) and the test programs in obj/tests/, with one log per run
# in obj/build.log.
#

set -eu

REPO=$(cd "$(dirname "$0")/.." && pwd)
SRC=$REPO/freebsd
OBJ=$REPO/obj
. "$REPO/tools/source.sh"
TREE=$OBJ/ktree
LOG=$OBJ/build.log
KCONF=$OBJ/kconf

# Directories of BASE replaced by ours, relative to the top of the tree.
# The module Makefiles are copied, not linked: make works in a directory's
# real location, where a link would lead "../Makefile.inc" out of the tree
# into freebsd/, which has none, and make then finds the same file again
# and includes it without end.
# Entries are directories or single files.  A single file is used where
# BASE's directory holds FreeBSD's own files as well, such as sys/dev/hid.
LINKS="sys/netgraph/bluetooth sys/dev/hid/bthid.c sys/dev/hid/bthid.h
    sys/dev/hid/xbox_btgp.c sys/dev/hid/ps5dsense_bt.c
    tests/sys/hid/bthid_descs.h"
COPIES="sys/modules/netgraph/bluetooth sys/modules/hid/bthid
    sys/modules/hid/xbox_btgp sys/modules/hid/ps5dsense_bt"
MODULES="sys/modules/netgraph/bluetooth sys/modules/hid/bthid
    sys/modules/hid/xbox_btgp sys/modules/hid/ps5dsense_bt"
TESTS="tests/sys/hid/bthid_info.c tests/sys/hid/bthid_fake.c
    tests/sys/hid/bthid_stress.c"

die() {
	echo "build-modules: $*" >&2
	exit 1
}

# refuse message...: the modules cannot be built with the kernel's
# options.  Status 3, after the rest of the build.
refused=
refuse() {
	refused="$*"
}

# kconf: sets KB, the kernel build directory whose opt_*.h the modules
# are built with, or calls refuse.
kconf() {
	KB=
	_kv=$(src_kernel_version)
	if [ -n "${KERNBUILDDIR:-}" ]; then
		if [ ! -d "$KERNBUILDDIR" ]; then
			refuse "KERNBUILDDIR=$KERNBUILDDIR is not a folder"
			return
		fi
		_kb=$(cd "$KERNBUILDDIR" && pwd -P)
		if [ ! -f "$_kb/opt_global.h" ]; then
			refuse "KERNBUILDDIR=$_kb has no opt_global.h: it is" \
			    "not a kernel build directory"
			return
		fi
		if ! grep -qaF -- "$_kv" "$_kb/kernel" 2> /dev/null; then
			refuse "KERNBUILDDIR=$_kb is not the build directory of" \
			    "the running kernel: its kernel file does not hold" \
			    "\"$_kv\""
			return
		fi
		KB=$_kb
		echo "options: $KB (KERNBUILDDIR)" | tee -a "$LOG"
		return
	fi
	case ${CONFTXT:-} in
	none)	_conf= ;;
	'')	_conf=$(sysctl -n kern.conftxt 2> /dev/null) || _conf= ;;
	*)	_conf=$(cat "$CONFTXT") ;;
	esac
	if [ -z "$_conf" ]; then
		refuse "the running kernel has no kern.conftxt (it was built" \
		    "without options INCLUDE_CONFIG_FILE), so its options" \
		    "are not known.  Add that option and build the kernel" \
		    "again; or give KERNBUILDDIR, that kernel's build" \
		    "directory; or build and install the modules by hand" \
		    "(README.md, \"Patching by hand\")"
		return
	fi
	rm -rf "$KCONF"
	mkdir -p "$KCONF"
	printf '%s\n' "$_conf" > "$KCONF/KERNEL"
	# config(8) is run from the source's conf folder, where it finds
	# ../../conf (as tools/build-debug.sh does); it writes only into the
	# directory given with -d, and compiles nothing.
	(cd "$BASE/sys/$(uname -m)/conf" &&
	    config -d "$KCONF/build" "$KCONF/KERNEL") >> "$LOG" 2>&1 ||
	    die "config of kern.conftxt failed: see $LOG"
	[ -f "$KCONF/build/opt_global.h" ] ||
	    die "config wrote no opt_global.h: see $LOG"
	KB=$KCONF/build
	echo "options: kern.conftxt, by config into $KB" | tee -a "$LOG"
}

check_base() {
	[ "$(id -u)" -ne 0 ] || die "do not run as root"
	src_chosen "$OBJ/source" || die "$SRC_WHY (see tools/get-source.sh)"
	[ -z "$SRC_WARN" ] || echo "build-modules: WARNING: $SRC_WARN" >&2
}

# Make $TREE/$1 a real directory holding links to everything in BASE/$1,
# unless it is one already.
open_dir() {
	[ -L "$TREE/$1" ] && rm "$TREE/$1"
	[ -d "$TREE/$1" ] && return 0
	mkdir -p "$TREE/$1"
	# A directory that only this repository has, such as tests/sys/hid
	[ -d "$BASE/$1" ] || return 0
	for e in "$BASE/$1"/*; do
		ln -s "$e" "$TREE/$1/"
	done
}

# Replace $TREE/$2 with freebsd/$2, by link or copy ($1), opening each
# directory on the way.
graft() {
	path=
	rest=$2
	while [ "${rest#*/}" != "$rest" ]; do
		path=${path:+$path/}${rest%%/*}
		rest=${rest#*/}
		open_dir "$path"
	done
	path=${path:+$path/}$rest
	[ -e "$SRC/$path" ] || die "missing $SRC/$path"
	rm -f "$TREE/$path"
	case "$1" in
	link)	ln -s "$SRC/$path" "$TREE/$path" ;;
	copy)	cp -Rp "$SRC/$path" "$TREE/$path" ;;
	esac
}

make_tree() {
	rm -rf "$TREE" "$OBJ/build" "$OBJ/modules" "$OBJ/tests"
	mkdir -p "$TREE"
	for e in "$BASE"/*; do
		ln -s "$e" "$TREE/"
	done
	for g in $LINKS $TESTS; do
		graft link "$g"
	done
	for g in $COPIES; do
		graft copy "$g"
	done
}

build() {
	# config.mk looks for the *_if.m files with find, which does not
	# follow the links in the tree, so the list comes from BASE.
	mpath=$(find "$BASE/sys/" -name '*_if.m' | tr '\n' ' ')
	# MAKEOBJDIRPREFIX works only from the environment (bsd.obj.mk), and
	# "make obj" must come first, or objects land in freebsd/.
	for m in $MODULES; do
		for target in obj all; do
			env MAKEOBJDIRPREFIX="$OBJ/build" make -C "$TREE/$m" \
			    -m "$MK" -j "$(sysctl -n hw.ncpu)" \
			    SRCTOP="$TREE" SYSDIR="$TREE/sys" \
			    KERNBUILDDIR="$KB" \
			    __MPATH="$mpath" "$target" >> "$LOG" 2>&1 ||
			    die "make $target in $m failed: see $LOG"
		done
	done
	mkdir -p "$OBJ/modules"
	find "$OBJ/build" -name '*.ko' -exec cp {} "$OBJ/modules/" \;
	# The kernel they were built for, which install-bth.sh looks for in
	# the kernel folder it puts them in
	src_kernel_version > "$OBJ/modules/KERNEL"
}

# Test programs: one C file each, built with the headers from the tree,
# so they see this repository's, not those installed in /usr/include.
build_tests() {
	mkdir -p "$OBJ/tests"
	for t in $TESTS; do
		out=$OBJ/tests/$(basename "$t" .c)
		echo "cc $t" >> "$LOG"
		cc -std=c11 -O2 -Wall -Wextra -Werror=implicit-function-declaration \
		    -I"$TREE/sys" -o "$out" "$TREE/$t" -lnv -ldevctl -lpthread >> "$LOG" 2>&1 ||
		    die "cc $t failed: see $LOG"
	done
}

# The build must not have written anything into freebsd/.  Anything there
# newer than the mark made at the start fails the check; a directory's
# time changes when a file in it is added or removed.  Files not yet
# committed are allowed.
check_clean() {
	written=$(find "$SRC" -newer "$OBJ/build-start" -print)
	[ -z "$written" ] || die "the build wrote into freebsd/:" "$written"
}

check_base
mkdir -p "$OBJ"
: > "$LOG"
echo "base:   $BASE, $SRC_DESC; share/mk $MK" | tee -a "$LOG"
echo "source: $SRC at $(git -C "$REPO" rev-parse --short=12 HEAD)" | tee -a "$LOG"
touch "$OBJ/build-start"
make_tree
kconf
[ -n "$refused" ] || build
build_tests
check_clean
if [ -n "$refused" ]; then
	echo "built:" $(cd "$OBJ/tests" && ls)
	echo "compiler warnings: $(grep -c 'warning:' "$LOG" || true) (see $LOG)"
	echo "build-modules: the modules are not built: $refused" >&2
	exit 3
fi
echo "built:" $(cd "$OBJ/modules" && ls *.ko) $(cd "$OBJ/tests" && ls)
echo "compiler warnings: $(grep -c 'warning:' "$LOG" || true) (see $LOG)"
