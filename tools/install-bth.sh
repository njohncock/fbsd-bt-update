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
# Install this stack from what is already built in obj/ (tools/build.sh):
# its kernel modules in a kernel folder of their own, its users and
# groups, programs, startup script, manual pages and log settings (D135,
# F11 part 3).  The optional gamepad drivers have their own script,
# tools/install-gamepads.sh (D490).  Builds nothing, and starts, stops or loads nothing:
# start bth afterwards on that kernel (docs/settings.md).
#
# usage: tools/install-bth.sh [-n] [-u] [-r] [-K]
#
#   -n	Only print what would be done; needs no root.
#   -u	Put this project's ng_ubt in the kernel folder too.  Its one change
#	is the Intel AX201 fix (L3, K195), which other adapters do not
#	need; without -u the folder keeps the ng_ubt it has, stock when
#	the folder is made.
#   -r	Make the kernel folder again from /boot/kernel, when its kernel is
#	no longer the same as /boot/kernel's (a FreeBSD update since).
#   -K	Allow KERNDIR=/boot/kernel: this project's modules then replace
#	the base system's, a FreeBSD update or pkg upgrade puts the stock
#	ones back (after which bth does not start), and there is no kernel
#	without them to go back to.
#
# The kernel folder, KERNDIR, is /boot/kernel.btupdate unless set, and
# must be a folder in /boot: any name but kernel (unless -K) and
# kernel.old.  If it is not there it is made by copying /boot/kernel,
# with the space checked first.  The modules must have been built for
# the kernel in it: obj/modules/KERNEL, written by build-modules.sh,
# must be found in its kernel file.  When build.sh built no modules (it
# had no kernel options to build them with, task F13), there is no
# obj/modules: the script then installs only what needs no module, makes
# no kernel folder, and says that the modules can be built and installed
# by hand; -u and -r are refused then.
#
# What goes where (PREFIX may be set, /usr/local by default):
#
#   obj/modules/{ng_bluetooth,ng_hci,ng_l2cap,ng_btsocket,bthid}.ko
#					${KERNDIR}/	(ng_ubt.ko with -u)
#   obj/prog/.../bluetoothd	${PREFIX}/sbin/bluetoothd
#   obj/prog/.../btctl		${PREFIX}/bin/btctl
#   freebsd/libexec/rc/rc.d/bth	${PREFIX}/etc/rc.d/bth
#   .../btctl/btctl.1		${PREFIX}/share/man/man1/btctl.1
#   .../bluetoothd/bluetoothd.8	${PREFIX}/share/man/man8/bluetoothd.8
#   .../bluetoothd.syslog.conf	${PREFIX}/etc/syslog.d/bluetoothd.conf
#   .../bluetoothd.newsyslog.conf ${PREFIX}/etc/newsyslog.conf.d/bluetoothd.conf
#
# and /var/log/bluetoothd.log is created, empty, if it is not there:
# syslogd does not create a file.  syslogd is not reloaded: the script
# says when that is needed.
#
# The user _bluetooth (uid 27) and the groups _bluetooth (27) and
# bluetooth (28) are made with pw if missing (docs/casper.md section 7);
# if a number is taken by another name the script stops before changing
# anything.  People are added to bluetooth by hand.
#
# A file already there and different is first copied to /var/backups/bth/,
# replacing the copy kept from the time before, so going back is one copy
# for each file.  Not beside it: rc runs every executable file with a
# "# PROVIDE:" line in a local rc.d directory (rc.subr,
# find_local_scripts_new()), so a saved script there would start too.
# Modules in a folder just made are not backed up: /boot/kernel has them.
# A file that is the same is left alone.  kldxref is run on KERNDIR when
# a module changed.
#
# ROOT, for the tests, puts everything under another folder, given to
# pw as -R; there it may run as an ordinary user, and files are not
# given to root.
#

set -eu

REPO=$(cd "$(dirname "$0")/.." && pwd)
ROOT=${ROOT:-}
PREFIX=$ROOT${PREFIX:-/usr/local}
BOOT=$ROOT/boot
KERNDIR=$ROOT${KERNDIR:-/boot/kernel.btupdate}
BACKUP=$ROOT/var/backups/bth
VARLOG=$ROOT/var/log
PROG=$REPO/obj/prog$REPO/freebsd/$(uname -m).$(uname -p)
MODS=$REPO/obj/modules
USAGE="usage: $0 [-n] [-u] [-r] [-K]"

dry=false ubt=false remake=false main=false
while getopts nurK opt; do
	case $opt in
	n) dry=true ;;
	u) ubt=true ;;
	r) remake=true ;;
	K) main=true ;;
	*) echo "$USAGE" >&2; exit 2 ;;
	esac
done
shift $((OPTIND - 1))
[ $# -eq 0 ] || { echo "$USAGE" >&2; exit 2; }

die() {
	echo "$0: $*" >&2
	exit 1
}

if [ "$(id -u)" -eq 0 ]; then
	OWN="-o root -g wheel"
elif $dry || [ -n "$ROOT" ]; then
	OWN=
else
	die "run as root, or with -n to see what it would do"
fi
PW="pw${ROOT:+ -R $ROOT}"

run() {
	echo "  $*"
	$dry || "$@"
}

# --- Checks, before anything is changed

case $KERNDIR in
"$BOOT"/*/*|"$BOOT"/) die "KERNDIR must be a folder in /boot" ;;
"$BOOT"/*) ;;
*) die "KERNDIR must be a folder in /boot" ;;
esac
kname=${KERNDIR#"$BOOT"/}
case $kname in
kernel.old) die "KERNDIR may not be /boot/kernel.old: the loader and" \
    "make installkernel use it for the kernel before" ;;
kernel)
	$main || die "KERNDIR=/boot/kernel replaces base-system modules," \
	    "which a FreeBSD update puts back, and leaves no kernel" \
	    "without them; give -K to do it anyway"
	! $remake || die "-r does not apply to /boot/kernel"
	;;
esac
[ -f "$BOOT/kernel/kernel" ] || die "$BOOT/kernel/kernel is not there"

nomods=false
if [ ! -d "$MODS" ]; then
	nomods=true
	! $ubt || die "-u: no modules are built (tools/build.sh said why)"
	! $remake || die "-r: no modules are built (tools/build.sh said why)"
elif [ ! -f "$MODS/KERNEL" ]; then
	die "$MODS/KERNEL is not there: run tools/build.sh"
fi
built=$(cat "$MODS/KERNEL" 2> /dev/null || :)

# Is the kernel in folder $1 the one the modules were built for?
built_for() {
	grep -a -F -q -- "$built" "$1/kernel"
}

make_folder=false
if $nomods; then
	:
elif [ ! -d "$KERNDIR" ]; then
	make_folder=true
elif [ ! -f "$KERNDIR/kernel" ]; then
	die "$KERNDIR has no kernel in it"
elif [ "$kname" != kernel ] &&
    ! cmp -s "$KERNDIR/kernel" "$BOOT/kernel/kernel"; then
	if $remake; then
		make_folder=true
	else
		echo "$0: note: $KERNDIR/kernel is not the same as" \
		    "/boot/kernel/kernel (a FreeBSD update since?); -r makes" \
		    "the folder again from /boot/kernel" >&2
	fi
fi
if $nomods; then
	:
elif $make_folder; then
	built_for "$BOOT/kernel" || die "the modules in obj/ were built for" \
	    "\"$built\", not the kernel in /boot/kernel: run tools/build.sh"
else
	built_for "$KERNDIR" || die "the modules in obj/ were built for" \
	    "\"$built\", not the kernel in $KERNDIR:" \
	    "run tools/build.sh, or give -r if /boot/kernel is newer"
fi

# check_id kind name number: 0 if there, 1 if missing; stops if the
# number belongs to another name
check_id() {
	kind=$1 name=$2 num=$3
	if $PW "${kind}show" -n "$name" > /dev/null 2>&1; then
		have=$($PW "${kind}show" -n "$name" | cut -d: -f3)
		[ "$have" = "$num" ] || echo "$0: note: $kind $name is there" \
		    "as $have, not $num; it is used as it is" >&2
		return 0
	fi
	if [ "$kind" = user ]; then
		other=$($PW usershow -u "$num" 2> /dev/null | cut -d: -f1) || :
	else
		other=$($PW groupshow -g "$num" 2> /dev/null | cut -d: -f1) || :
	fi
	[ -z "$other" ] || die "$kind $name is missing, and its number $num" \
	    "is taken by $other (docs/casper.md section 7)"
	return 1
}
need_g27=false need_u27=false need_g28=false
check_id group _bluetooth 27 || need_g27=true
check_id user _bluetooth 27 || need_u27=true
check_id group bluetooth 28 || need_g28=true

$nomods || for m in ng_bluetooth ng_hci ng_l2cap ng_btsocket bthid ng_ubt; do
	[ -f "$MODS/$m.ko" ] || die "$MODS/$m.ko is not built"
done

# --- Changes

changed_module=false
changed_syslog=false

# put source destination mode
put() {
	src=$1 dst=$2 mode=$3
	[ -f "$src" ] || die "$src is not built"
	new=$(sha256 -q "$src")
	echo "$dst: $(echo "$new" | cut -c1-16)"
	if [ -f "$dst" ]; then
		old=$(sha256 -q "$dst")
		if [ "$old" = "$new" ]; then
			echo "  already installed"
			return
		fi
		echo "  replaces $(echo "$old" | cut -c1-16)"
		if ! $make_folder || [ "${dst%/*}" != "$KERNDIR" ]; then
			run install -d $OWN -m 700 "$BACKUP"
			run install $OWN -m 400 "$dst" \
			    "$BACKUP/$(basename "$dst")"
		fi
	fi
	[ -d "${dst%/*}" ] || run install -d $OWN -m 755 "${dst%/*}"
	run install $OWN -m "$mode" "$src" "$dst"
	case $dst in
	*.ko) changed_module=true ;;
	*/syslog.d/*) changed_syslog=true ;;
	esac
}

$dry && echo "Dry run: nothing is changed."

if $make_folder; then
	need=$(du -sk "$BOOT/kernel" | cut -f1)
	free=$(df -k "$BOOT" | awk 'NR == 2 { print $4 }')
	echo "$KERNDIR: made from /boot/kernel, $((need / 1024)) MiB" \
	    "($((free / 1024)) MiB free)"
	[ "$free" -gt $((need + need / 10)) ] || die "not enough space in" \
	    "/boot for a copy of /boot/kernel"
	if [ -f "$KERNDIR/xbox_btgp.ko" ]; then
		echo "$0: note: $KERNDIR has xbox_btgp, and the new folder" \
		    "will not: tools/install-gamepads.sh puts it in" \
		    "/boot/modules" >&2
	fi
	if [ -d "$KERNDIR" ] &&
	    cmp -s "$KERNDIR/ng_ubt.ko" "$MODS/ng_ubt.ko" && ! $ubt; then
		echo "$0: note: $KERNDIR has this project's ng_ubt, and the" \
		    "new folder has the stock one: give -u to keep it" >&2
	fi
	run rm -rf "$KERNDIR.new"
	run cp -Rp "$BOOT/kernel" "$KERNDIR.new"
	[ ! -d "$KERNDIR" ] || run rm -rf "$KERNDIR"
	run mv "$KERNDIR.new" "$KERNDIR"
	changed_module=true
	if $dry; then
		# Nothing was copied: compare against what would be
		KERNDIR_SEEN=$BOOT/kernel
	fi
fi
if $nomods; then
	echo "kernel modules: none built, so no kernel folder is made"
fi
$nomods || for m in ng_bluetooth ng_hci ng_l2cap ng_btsocket bthid; do
	put "$MODS/$m.ko" "$KERNDIR/$m.ko" 555
done
if $nomods; then
	:
elif [ -f "${KERNDIR_SEEN:-$KERNDIR}/xbox_btgp.ko" ] && ! $make_folder; then
	echo "$KERNDIR/xbox_btgp.ko: left as it is, from an earlier -x;" \
	    "it is found before /boot/modules (tools/install-gamepads.sh)"
fi
if $nomods; then
	:
elif $ubt; then
	put "$MODS/ng_ubt.ko" "$KERNDIR/ng_ubt.ko" 555
else
	have=${KERNDIR_SEEN:-$KERNDIR}/ng_ubt.ko
	if cmp -s "$have" "$MODS/ng_ubt.ko"; then
		echo "$KERNDIR/ng_ubt.ko: this project's, left as it is"
	elif cmp -s "$have" "$BOOT/kernel/ng_ubt.ko"; then
		echo "$KERNDIR/ng_ubt.ko: the stock one, left as it is (-u" \
		    "puts this project's there)"
	else
		echo "$KERNDIR/ng_ubt.ko: neither the stock one nor this" \
		    "project's, left as it is"
	fi
fi
if $changed_module; then
	run kldxref "$KERNDIR"
fi

if $need_g27; then
	run $PW groupadd _bluetooth -g 27
fi
if $need_u27; then
	run $PW useradd _bluetooth -u 27 -g 27 -d /var/empty \
	    -s /usr/sbin/nologin -c "Bluetooth Daemon"
fi
if $need_g28; then
	run $PW groupadd bluetooth -g 28
fi
$need_g27 || $need_u27 || $need_g28 ||
    echo "users: _bluetooth and the group bluetooth already there"

put "$PROG/usr.sbin/bluetooth/bluetoothd/bluetoothd" \
    "$PREFIX/sbin/bluetoothd" 555
put "$PROG/usr.bin/bluetooth/btctl/btctl" "$PREFIX/bin/btctl" 555
put "$REPO/freebsd/libexec/rc/rc.d/bth" "$PREFIX/etc/rc.d/bth" 555
# The manual pages, from the source (task F7)
SRC=$REPO/freebsd/usr.sbin/bluetooth
put "$REPO/freebsd/usr.bin/bluetooth/btctl/btctl.1" \
    "$PREFIX/share/man/man1/btctl.1" 444
put "$SRC/bluetoothd/bluetoothd.8" "$PREFIX/share/man/man8/bluetoothd.8" 444
# bluetoothd's own log file, as well as daemon.log
put "$SRC/bluetoothd/bluetoothd.syslog.conf" \
    "$PREFIX/etc/syslog.d/bluetoothd.conf" 444
put "$SRC/bluetoothd/bluetoothd.newsyslog.conf" \
    "$PREFIX/etc/newsyslog.conf.d/bluetoothd.conf" 444
[ -f "$VARLOG/bluetoothd.log" ] || run install $OWN -m 644 \
    /dev/null "$VARLOG/bluetoothd.log"
$changed_syslog && echo "The log settings are new: service syslogd reload"
$need_g28 && echo "To give someone Control: pw groupmod bluetooth -m <user>"
if $nomods; then
	echo "Done, without the kernel modules: build.sh could not build them" \
	    "with the running kernel's options.  Build and install them by" \
	    "hand (README.md, \"Patching by hand\"; docs/settings.md, \"To" \
	    "install it by hand\"), then start bth on that kernel."
	exit 0
fi
echo "Done. Start bth on the kernel in $KERNDIR (docs/settings.md)."
