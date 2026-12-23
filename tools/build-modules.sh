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
# The base is a clean checkout of the exact commit the running kernel was
# built from (uname -v), by default ../freebsd-src-15.1 beside this
# repository; set BASE to use another.  The build stops if the commit
# differs or the checkout has changes.  /usr/src is not used: its contents
# cannot be identified reliably (PROVENANCE D49).
#
# The modules are compiled in a tree of links that is BASE everywhere
# except the directories this repository holds, which point at freebsd/.
# Method adapted from fbsd-ble's tools/local-install.sh (PROVENANCE S2).
#
# Output: obj/modules/*.ko, with one log per run in obj/build.log.
#

set -eu

REPO=$(cd "$(dirname "$0")/.." && pwd)
SRC=$REPO/freebsd
OBJ=$REPO/obj
BASE=${BASE:-$(cd "$REPO/.." && pwd)/freebsd-src-15.1}
TREE=$OBJ/ktree
LOG=$OBJ/build.log

# Directories of BASE replaced by ours, relative to the top of the tree.
# The module Makefiles are copied, not linked: make works in a directory's
# real location, where a link would lead "../Makefile.inc" out of the tree
# into freebsd/, which has none, and make then finds the same file again
# and includes it without end.
LINKS="sys/netgraph/bluetooth"
COPIES="sys/modules/netgraph/bluetooth"

die() {
	echo "build-modules: $*" >&2
	exit 1
}

check_base() {
	[ "$(id -u)" -ne 0 ] || die "do not run as root"
	[ -f "$BASE/sys/conf/kmod.mk" ] ||
	    die "no FreeBSD source in $BASE (set BASE)"

	# uname -v names the commit as "...-nNNNNNN-<12 hex digits> ..."
	kern=$(uname -v | sed -n 's/.*-n[0-9]*-\([0-9a-f]\{12\}\).*/\1/p')
	[ -n "$kern" ] ||
	    die "cannot find a commit in uname -v: $(uname -v)"
	head=$(git -C "$BASE" rev-parse HEAD) ||
	    die "$BASE is not a git checkout"
	case "$head" in
	"$kern"*) ;;
	*)	die "$BASE is at ${head%"${head#????????????}"}," \
		    "but the running kernel was built from $kern" ;;
	esac
	[ -z "$(git -C "$BASE" status --porcelain)" ] ||
	    die "$BASE has changes; it must be a clean checkout"
}

# Make $TREE/$1 a real directory holding links to everything in BASE/$1,
# unless it is one already.
open_dir() {
	[ -L "$TREE/$1" ] && rm "$TREE/$1"
	[ -d "$TREE/$1" ] && return 0
	mkdir -p "$TREE/$1"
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
	[ -d "$SRC/$path" ] || die "missing $SRC/$path"
	rm -f "$TREE/$path"
	case "$1" in
	link)	ln -s "$SRC/$path" "$TREE/$path" ;;
	copy)	cp -Rp "$SRC/$path" "$TREE/$path" ;;
	esac
}

make_tree() {
	rm -rf "$TREE" "$OBJ/build" "$OBJ/modules"
	mkdir -p "$TREE"
	for e in "$BASE"/*; do
		ln -s "$e" "$TREE/"
	done
	for g in $LINKS; do
		graft link "$g"
	done
	for g in $COPIES; do
		graft copy "$g"
	done
}

build() {
	mods=$TREE/sys/modules/netgraph/bluetooth
	# config.mk looks for the *_if.m files with find, which does not
	# follow the links in the tree, so the list comes from BASE.
	mpath=$(find "$BASE/sys/" -name '*_if.m' | tr '\n' ' ')
	# MAKEOBJDIRPREFIX works only from the environment (bsd.obj.mk), and
	# "make obj" must come first, or objects land in freebsd/.
	for target in obj all; do
		env MAKEOBJDIRPREFIX="$OBJ/build" make -C "$mods" \
		    -m "$BASE/share/mk" -j "$(sysctl -n hw.ncpu)" \
		    SRCTOP="$TREE" SYSDIR="$TREE/sys" __MPATH="$mpath" \
		    "$target" >> "$LOG" 2>&1 ||
		    die "make $target failed: see $LOG"
	done
	mkdir -p "$OBJ/modules"
	find "$OBJ/build" -name '*.ko' -exec cp {} "$OBJ/modules/" \;
}

# The build must not have written anything into freebsd/
check_clean() {
	[ -z "$(git -C "$REPO" status --porcelain --ignored -- freebsd)" ] ||
	    die "the build wrote into freebsd/:" \
		"$(git -C "$REPO" status --porcelain --ignored -- freebsd)"
}

check_base
mkdir -p "$OBJ"
: > "$LOG"
echo "base:   $BASE at $(git -C "$BASE" rev-parse --short=12 HEAD)" | tee -a "$LOG"
echo "source: $SRC at $(git -C "$REPO" rev-parse --short=12 HEAD)" | tee -a "$LOG"
make_tree
build
check_clean
echo "built:" $(cd "$OBJ/modules" && ls)
echo "compiler warnings: $(grep -c 'warning:' "$LOG" || true) (see $LOG)"
