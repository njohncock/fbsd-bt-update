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
# Install this stack's programs, startup script and bthid module from
# what is already built in obj/ (D135).  Builds nothing, and starts,
# stops or loads nothing: restart bth afterwards to use what is installed.
#
# usage: tools/install-bth.sh [-n]
#
#   -n	Only print what would be done; needs no root.
#
# What goes where (PREFIX and KERNDIR may be set in the environment):
#
#   obj/prog/.../bluetoothd	${PREFIX}/sbin/bluetoothd	(/usr/local)
#   obj/prog/.../btctl		${PREFIX}/bin/btctl
#   freebsd/libexec/rc/rc.d/bth	${PREFIX}/etc/rc.d/bth
#   .../btctl/btctl.1		${PREFIX}/share/man/man1/btctl.1
#   .../bluetoothd/bluetoothd.8	${PREFIX}/share/man/man8/bluetoothd.8
#   obj/modules/bthid.ko	${KERNDIR}/bthid.ko	(/boot/kernel.btupdate)
#   .../bluetoothd.syslog.conf	${PREFIX}/etc/syslog.d/bluetoothd.conf
#   .../bluetoothd.newsyslog.conf ${PREFIX}/etc/newsyslog.conf.d/bluetoothd.conf
#
# and /var/log/bluetoothd.log is created, empty, if it is not there:
# syslogd does not create a file.  syslogd is not reloaded: the script
# says when that is needed.
#
# A file already there and different is first copied to /var/backups/bth/,
# replacing the copy kept from the time before, so going back is one copy
# for each file.  Not beside it: rc runs every executable file with a
# "# PROVIDE:" line in a local rc.d directory (rc.subr,
# find_local_scripts_new()), so a saved script there would start too.
# A file that is the same is left alone.  kldxref is run on KERNDIR when
# the module changed, as an installed module would have it.
#

set -eu

REPO=$(cd "$(dirname "$0")/.." && pwd)
PREFIX=${PREFIX:-/usr/local}
KERNDIR=${KERNDIR:-/boot/kernel.btupdate}
BACKUP=/var/backups/bth
PROG=$REPO/obj/prog$REPO/freebsd/$(uname -m).$(uname -p)/usr.sbin/bluetooth

dry=false
while getopts n opt; do
	case $opt in
	n) dry=true ;;
	*) echo "usage: $0 [-n]" >&2; exit 2 ;;
	esac
done
shift $((OPTIND - 1))
[ $# -eq 0 ] || { echo "usage: $0 [-n]" >&2; exit 2; }

if ! $dry && [ "$(id -u)" -ne 0 ]; then
	echo "$0: run as root, or with -n to see what it would do" >&2
	exit 1
fi
if [ ! -d "$KERNDIR" ]; then
	echo "$0: $KERNDIR is not there: this stack's kernel modules" \
	    "are installed in it (docs/testing.md)" >&2
	exit 1
fi

run() {
	echo "  $*"
	$dry || "$@"
}

changed_module=false
changed_syslog=false

# put source destination mode
put() {
	src=$1 dst=$2 mode=$3
	if [ ! -f "$src" ]; then
		echo "$0: $src is not built" >&2
		exit 1
	fi
	new=$(sha256 -q "$src")
	echo "$dst: $(echo "$new" | cut -c1-16)"
	if [ -f "$dst" ]; then
		old=$(sha256 -q "$dst")
		if [ "$old" = "$new" ]; then
			echo "  already installed"
			return
		fi
		echo "  replaces $(echo "$old" | cut -c1-16)"
		run install -d -o root -g wheel -m 700 "$BACKUP"
		run install -o root -g wheel -m 400 "$dst" \
		    "$BACKUP/$(basename "$dst")"
	fi
	run install -o root -g wheel -m "$mode" "$src" "$dst"
	case $dst in
	*.ko) changed_module=true ;;
	*/syslog.d/*) changed_syslog=true ;;
	esac
}

$dry && echo "Dry run: nothing is changed."
put "$PROG/bluetoothd/bluetoothd" "$PREFIX/sbin/bluetoothd" 555
put "$PROG/btctl/btctl" "$PREFIX/bin/btctl" 555
put "$REPO/freebsd/libexec/rc/rc.d/bth" "$PREFIX/etc/rc.d/bth" 555
# The manual pages, from the source (task F7)
SRC=$REPO/freebsd/usr.sbin/bluetooth
for d in man1 man8; do
	[ -d "$PREFIX/share/man/$d" ] || run install -d -o root -g wheel \
	    -m 755 "$PREFIX/share/man/$d"
done
put "$SRC/btctl/btctl.1" "$PREFIX/share/man/man1/btctl.1" 444
put "$SRC/bluetoothd/bluetoothd.8" "$PREFIX/share/man/man8/bluetoothd.8" 444
put "$REPO/obj/modules/bthid.ko" "$KERNDIR/bthid.ko" 555
# bluetoothd's own log file, as well as daemon.log
for d in syslog.d newsyslog.conf.d; do
	[ -d "$PREFIX/etc/$d" ] || run install -d -o root -g wheel -m 755 \
	    "$PREFIX/etc/$d"
done
put "$SRC/bluetoothd/bluetoothd.syslog.conf" \
    "$PREFIX/etc/syslog.d/bluetoothd.conf" 444
put "$SRC/bluetoothd/bluetoothd.newsyslog.conf" \
    "$PREFIX/etc/newsyslog.conf.d/bluetoothd.conf" 444
[ -f /var/log/bluetoothd.log ] || run install -o root -g wheel -m 644 \
    /dev/null /var/log/bluetoothd.log
if $changed_module; then
	run kldxref "$KERNDIR"
fi
$changed_syslog && echo "The log file is new: service syslogd reload"
echo "Done. Restart bth to use it: service bth restart (or onerestart)."
