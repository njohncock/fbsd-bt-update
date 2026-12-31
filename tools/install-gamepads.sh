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
# Install the optional gamepad drivers, built by tools/build.sh, in
# /boot/modules, apart from this stack's own install (D490):
#
#   xbox_btgp	the Xbox Wireless Controller over Bluetooth LE (task G6b)
#   ps5dsense_bt	the DualSense over Classic Bluetooth (task G7f)
#
# /boot/modules is on the kernel's module path after the kernel's own
# folder (kern.module_path), so they are found with any kernel folder;
# they need only base's hgame, hidmap and evdev, and attach only to
# devices bthid makes.  Loads nothing: kld_list in /etc/rc.conf loads
# them at boot, before any controller connects.
#
# usage: tools/install-gamepads.sh [-n] [-r] [driver ...]
#
#   -n	Only print what would be done; needs no root.
#   -r	Remove the drivers from /boot/modules instead.
#
# Without a driver named, both.  A file that is the same is left alone,
# and kldxref is run on /boot/modules when one changed.  A copy of a
# driver in a kernel folder (an earlier install-bth.sh -x put xbox_btgp
# there) is found before /boot/modules: the script says so, and leaves
# it for you to remove.  ROOT, for the tests, puts everything under
# another folder; there it may run as an ordinary user.
#

set -eu

REPO=$(cd "$(dirname "$0")/.." && pwd)
ROOT=${ROOT:-}
BOOT=$ROOT/boot
MODDIR=$BOOT/modules
MODS=$REPO/obj/modules
ALL="xbox_btgp ps5dsense_bt"
USAGE="usage: $0 [-n] [-r] [driver ...]"

dry=false remove=false
while getopts nr opt; do
	case $opt in
	n) dry=true ;;
	r) remove=true ;;
	*) echo "$USAGE" >&2; exit 2 ;;
	esac
done
shift $((OPTIND - 1))

die() {
	echo "$0: $*" >&2
	exit 1
}

drivers=${*:-$ALL}
for m in $drivers; do
	case " $ALL " in
	*" $m "*) ;;
	*) die "$m is not one of: $ALL" ;;
	esac
done

if [ "$(id -u)" -eq 0 ]; then
	OWN="-o root -g wheel"
elif $dry || [ -n "$ROOT" ]; then
	OWN=
else
	die "run as root, or with -n to see what it would do"
fi

run() {
	echo "  $*"
	$dry || "$@"
}

$dry && echo "Dry run: nothing is changed."
changed=false

if $remove; then
	for m in $drivers; do
		if [ -f "$MODDIR/$m.ko" ]; then
			echo "$MODDIR/$m.ko: removed"
			run rm -f "$MODDIR/$m.ko"
			changed=true
			! kldstat -q -n "$m" 2> /dev/null || echo "  $m is" \
			    "loaded: it stays until kldunload $m or a restart"
		else
			echo "$MODDIR/$m.ko: not there"
		fi
	done
	$changed && run kldxref "$MODDIR"
	echo "Done. Take the drivers out of kld_list in /etc/rc.conf."
	exit 0
fi

# --- Checks, before anything is changed
[ -f "$MODS/KERNEL" ] || die "$MODS/KERNEL is not there: run tools/build.sh"
built=$(cat "$MODS/KERNEL")
grep -a -F -q -- "$built" "$BOOT/kernel/kernel" || die "the modules in" \
    "obj/ were built for \"$built\", not the kernel in /boot/kernel:" \
    "run tools/build.sh"
for m in $drivers; do
	[ -f "$MODS/$m.ko" ] || die "$MODS/$m.ko is not built"
done

for m in $drivers; do
	new=$(sha256 -q "$MODS/$m.ko")
	echo "$MODDIR/$m.ko: $(echo "$new" | cut -c1-16)"
	if [ -f "$MODDIR/$m.ko" ]; then
		if [ "$(sha256 -q "$MODDIR/$m.ko")" = "$new" ]; then
			echo "  already installed"
			continue
		fi
		echo "  replaces $(sha256 -q "$MODDIR/$m.ko" | cut -c1-16)"
	fi
	[ -d "$MODDIR" ] || run install -d $OWN -m 755 "$MODDIR"
	run install $OWN -m 555 "$MODS/$m.ko" "$MODDIR/$m.ko"
	changed=true
done
$changed && run kldxref "$MODDIR"

# A copy in a kernel folder is found first, when that kernel runs
for k in "$BOOT"/kernel*; do
	for m in $drivers; do
		[ ! -f "$k/$m.ko" ] || echo "$0: note: $k/$m.ko is found" \
		    "before $MODDIR/$m.ko when that kernel runs: remove it" \
		    "(rm $k/$m.ko; kldxref $k) to use this one" >&2
	done
done
echo "Done. To load them at boot, added to kld_list in /etc/rc.conf:"
echo "  sysrc kld_list+=\"$drivers\""
