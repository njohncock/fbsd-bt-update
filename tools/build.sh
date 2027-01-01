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
# Build this stack: find or fetch the FreeBSD source (get-source.sh), then
# the kernel modules (build-modules.sh), then bluetoothd and btctl, with
# the source's share/mk.  Stops at the first failure.  Run as an ordinary
# user; installs nothing (tools/install-bth.sh does, as root).
#
# usage: tools/build.sh [-y] [-s dir [-F]]
#
#   -y, -s, -F	Given to get-source.sh: download without asking, use this
#		source tree, use it even if it fails the checks.
#
# Output: obj/modules/*.ko, and the programs under obj/prog/, where
# install-bth.sh looks for them; logs in obj/build.log (the modules) and
# obj/build-programs.log.
#

set -eu

REPO=$(cd "$(dirname "$0")/.." && pwd)
OBJ=$REPO/obj
LOG=$OBJ/build-programs.log
PROGS="usr.sbin/bluetooth/bluetoothd usr.bin/bluetooth/btctl"
. "$REPO/tools/source.sh"

die() {
	echo "build: $*" >&2
	exit 1
}

args=
while getopts yFs: opt; do
	case $opt in
	y) args="$args -y" ;;
	F) args="$args -F" ;;
	s) [ -d "$OPTARG" ] || die "$OPTARG is not a folder"
	   sdir=$(cd "$OPTARG" && pwd -P) ;;
	*) echo "usage: $0 [-y] [-s dir [-F]]" >&2; exit 2 ;;
	esac
done
shift $((OPTIND - 1))
[ $# -eq 0 ] || { echo "usage: $0 [-y] [-s dir [-F]]" >&2; exit 2; }
[ "$(id -u)" -ne 0 ] || die "run as an ordinary user, not root"

# shellcheck disable=SC2086
"$REPO/tools/get-source.sh" $args ${sdir:+-s "$sdir"} ||
    die "no source to build with"
# Status 3: the modules were refused (no kernel options to build them
# with); the programs are built all the same, for someone who builds the
# modules by hand (task F13).
mods=0
"$REPO/tools/build-modules.sh" || mods=$?
[ "$mods" -eq 0 ] || [ "$mods" -eq 3 ] || die "the kernel modules did not build"

src_chosen "$OBJ/source" progs || die "$SRC_WHY"
[ -z "$SRC_WARN" ] || echo "build: WARNING: $SRC_WARN" >&2
echo "programs: share/mk $PMK, $PMK_DESC" | tee "$LOG"
for d in $PROGS; do
	# The share/mk path is absolute: make -C changes directory first
	# (K256).  MAKEOBJDIRPREFIX works only from the environment.
	env MAKEOBJDIRPREFIX="$OBJ/prog" make -m "$PMK" \
	    -j "$(sysctl -n hw.ncpu)" SRCTOP="$REPO/freebsd" \
	    -C "$REPO/freebsd/$d" obj all >> "$LOG" 2>&1 ||
	    die "make in $d failed: see $LOG"
done
out=$OBJ/prog$REPO/freebsd/$(uname -m).$(uname -p)
for p in usr.sbin/bluetooth/bluetoothd/bluetoothd usr.bin/bluetooth/btctl/btctl; do
	[ -x "$out/$p" ] || die "$out/$p was not built"
	echo "built: ${p##*/} $(sha256 -q "$out/$p" | cut -c1-16)"
done
echo "compiler warnings: $(grep -c 'warning:' "$LOG" || true) (see $LOG)"
if [ "$mods" -eq 3 ]; then
	echo "build: the programs are built, but not the kernel modules" \
	    "(see above).  tools/install-bth.sh installs the programs" \
	    "only; the modules can be built and installed by hand" \
	    "(README.md, \"Patching by hand\")." >&2
	exit 1
fi
echo "Done. To install, as root: tools/install-bth.sh -n, then tools/install-bth.sh"
