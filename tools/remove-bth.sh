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
# Remove what tools/install-bth.sh installed (F11 part 4).  Run it after
# going back to the base system's stack (docs/settings.md): it stops if
# bth is still enabled or bluetoothd still running.  Stops and starts
# nothing.
#
# usage: tools/remove-bth.sh [-n] [-k] [-U] [-K]
#
#   -n	Only print what would be done; needs no root.
#   -k	Remove the kernel folder too (KERNDIR, /boot/kernel.btupdate
#	unless set), unless it is the kernel running now or the one
#	loader.conf names.
#   -U	Remove the user _bluetooth and the groups _bluetooth and
#	bluetooth too.
#   -K	For KERNDIR=/boot/kernel, where install-bth.sh -K put the modules:
#	the stock ones are put back from /var/backups/bth, and bthid.ko is
#	removed, with an xbox_btgp.ko an earlier install-bth.sh -x put
#	there.  The gamepad drivers in /boot/modules are removed by
#	tools/install-gamepads.sh -r.
#
# Removed: bluetoothd, btctl, the startup script bth, the two manual
# pages and the two log settings files under PREFIX (/usr/local unless
# set), and bth_enable, bth_bluetoothd and bth_btctl from rc.conf.  Kept:
# the kernel folder (without -k), the users (without -U), the saved
# devices and settings in /var/db/bluetooth, /var/log/bluetoothd.log and
# the copies in /var/backups/bth.
#
# ROOT, for the tests, puts everything under another folder, as in
# install-bth.sh; there rc.conf is changed with sysrc -f, and nothing
# running is looked at.
#

set -eu

ROOT=${ROOT:-}
PREFIX=$ROOT${PREFIX:-/usr/local}
BOOT=$ROOT/boot
KERNDIR=$ROOT${KERNDIR:-/boot/kernel.btupdate}
BACKUP=$ROOT/var/backups/bth
USAGE="usage: $0 [-n] [-k] [-U] [-K]"

dry=false kern=false users=false main=false
while getopts nkUK opt; do
	case $opt in
	n) dry=true ;;
	k) kern=true ;;
	U) users=true ;;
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

[ "$(id -u)" -eq 0 ] || $dry || [ -n "$ROOT" ] ||
    die "run as root, or with -n to see what it would do"
PW="pw${ROOT:+ -R $ROOT}"
if [ -n "$ROOT" ]; then
	SYSRC="sysrc -f $ROOT/etc/rc.conf"
else
	SYSRC=sysrc
fi

run() {
	echo "  $*"
	$dry || "$@"
}

# --- Checks, before anything is changed

case $($SYSRC -n bth_enable 2> /dev/null || :) in
[Yy][Ee][Ss]|[Tt][Rr][Uu][Ee]|[Oo][Nn]|1)
	die "bth is still enabled: go back to the base system's stack" \
	    "first (docs/settings.md)" ;;
esac
if [ -z "$ROOT" ] && pgrep -x bluetoothd > /dev/null; then
	die "bluetoothd is still running: service bth stop"
fi

case $KERNDIR in
"$BOOT"/*/*|"$BOOT"/|"${KERNDIR#"$BOOT"/}") die "KERNDIR must be a folder in /boot" ;;
esac
kname=${KERNDIR#"$BOOT"/}
case $kname in
kernel)
	$main || die "KERNDIR=/boot/kernel: give -K to put its stock" \
	    "modules back"
	! $kern || die "-k does not apply to /boot/kernel"
	;;
kernel.old) die "KERNDIR may not be /boot/kernel.old" ;;
esac
if $kern && [ -d "$KERNDIR" ]; then
	if [ -z "$ROOT" ] &&
	    [ "$(dirname "$(sysctl -n kern.bootfile)")" = "$KERNDIR" ]; then
		die "$KERNDIR is the kernel running now: restart into" \
		    "/boot/kernel first"
	fi
	if grep -Eq "^[[:space:]]*kernel=\"?$kname\"?([[:space:]#]|\$)" \
	    "$BOOT/loader.conf" "$BOOT/loader.conf.local" 2> /dev/null; then
		die "loader.conf names $kname as the kernel to start:" \
		    "change that first"
	fi
fi

# --- Changes

$dry && echo "Dry run: nothing is changed."

gone() {
	if [ -e "$1" ] || [ -L "$1" ]; then
		run rm -f "$1"
	else
		echo "$1: not there"
	fi
}

syslog=false
[ -e "$PREFIX/etc/syslog.d/bluetoothd.conf" ] && syslog=true
for f in sbin/bluetoothd bin/btctl etc/rc.d/bth \
    share/man/man1/btctl.1 share/man/man8/bluetoothd.8 \
    etc/syslog.d/bluetoothd.conf etc/newsyslog.conf.d/bluetoothd.conf; do
	gone "$PREFIX/$f"
done

for v in bth_enable bth_bluetoothd bth_btctl; do
	if $SYSRC -n "$v" > /dev/null 2>&1; then
		run $SYSRC -x "$v"
	fi
done

if [ "$kname" = kernel ]; then
	changed=false
	for m in ng_bluetooth ng_hci ng_l2cap ng_btsocket ng_ubt; do
		if [ -f "$BACKUP/$m.ko" ]; then
			if ! cmp -s "$BACKUP/$m.ko" "$KERNDIR/$m.ko"; then
				run install -m 555 "$BACKUP/$m.ko" "$KERNDIR/$m.ko"
				changed=true
			fi
		else
			echo "$KERNDIR/$m.ko: no copy in $BACKUP, left as it is"
		fi
	done
	for m in bthid xbox_btgp; do
		if [ -e "$KERNDIR/$m.ko" ]; then
			run rm -f "$KERNDIR/$m.ko"
			changed=true
		fi
	done
	if $changed; then
		run kldxref "$KERNDIR"
	fi
	echo "If a module was left as it is, reinstall the kernel package" \
	    "or run freebsd-update to put the stock one back."
elif $kern; then
	if [ -d "$KERNDIR" ]; then
		run rm -rf "$KERNDIR"
	else
		echo "$KERNDIR: not there"
	fi
else
	echo "$KERNDIR: kept (-k removes it)"
fi

if $users; then
	if $PW usershow -n _bluetooth > /dev/null 2>&1; then
		run $PW userdel -n _bluetooth
	fi
	# userdel removes the user's own group when no one else is in it
	if $dry && $PW usershow -n _bluetooth > /dev/null 2>&1; then
		echo "  (the group _bluetooth goes with the user, if empty)"
	elif ! $dry && $PW groupshow -n _bluetooth > /dev/null 2>&1; then
		run $PW groupdel -n _bluetooth
	elif $dry && $PW groupshow -n _bluetooth > /dev/null 2>&1; then
		run $PW groupdel -n _bluetooth
	fi
	if $PW groupshow -n bluetooth > /dev/null 2>&1; then
		run $PW groupdel -n bluetooth
	fi
else
	echo "users: kept (-U removes _bluetooth and the group bluetooth)"
fi

$syslog && echo "The log settings are gone: service syslogd reload"
echo "Kept: $ROOT/var/db/bluetooth, $ROOT/var/log/bluetoothd.log and" \
    "$BACKUP."
