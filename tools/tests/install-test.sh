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
# Tests for tools/install-bth.sh and tools/remove-bth.sh, as an ordinary user: each run puts
# everything under a scratch root folder (ROOT, and pw -R), with a small
# /boot/kernel made of a stand-in kernel file holding the running
# kernel's version and the stock Bluetooth modules from /boot/kernel.
# Needs what tools/build.sh builds in obj/; only reads the system.
#
# usage: tools/tests/install-test.sh
#
# Environment: SRCETC, a FreeBSD source tree's etc/ with master.passwd and
# group (/usr/src/etc).
#

set -u

REPO=$(cd "$(dirname "$0")/../.." && pwd)
. "$REPO/tools/tests/lib.sh"
IB=$REPO/tools/install-bth.sh
RB=$REPO/tools/remove-bth.sh
MODS=$REPO/obj/modules
SRCETC=${SRCETC:-/usr/src/etc}
T=$(mktemp -d)
R=$T/root
trap 'chmod -R u+w "$T" 2> /dev/null; rm -rf "$T"' EXIT

[ "$(id -u)" -ne 0 ] || { echo "run as an ordinary user"; exit 1; }
[ -f "$MODS/KERNEL" ] || { echo "run tools/build.sh first"; exit 1; }
[ -f "$SRCETC/master.passwd" ] && [ -f "$SRCETC/group" ] ||
    { echo "no master.passwd and group in $SRCETC (set SRCETC)"; exit 1; }

# Every path under the root, with its mode and, for files, its sum
snap() {
	(cd "$R" && find . | sort | while read -r f; do
		if [ -f "$f" ] && [ ! -L "$f" ]; then
			echo "$f $(stat -f %p "$f") $(sha256 -q "$f")"
		else
			echo "$f $(stat -f %p "$f")"
		fi
	done)
}
same_as() { snap | cmp -s - "$T/$1"; }

mkroot() {
	chmod -R u+w "$R" 2> /dev/null
	rm -rf "$R"
	mkdir -p "$R/boot/kernel" "$R/etc" "$R/var/log"
	{ echo "stand-in kernel"; sysctl -n kern.version; } > "$R/boot/kernel/kernel"
	for m in ng_bluetooth ng_hci ng_l2cap ng_btsocket ng_ubt ubtbcmfw; do
		cp /boot/kernel/$m.ko "$R/boot/kernel/"
	done
	kldxref "$R/boot/kernel"
	cp "$SRCETC/master.passwd" "$SRCETC/group" "$R/etc/"
	pwd_mkdb -i -p -d "$R/etc" "$R/etc/master.passwd"
	: > "$R/etc/rc.conf"
}

ib() { env ROOT="$R" "$IB" "$@"; }
ibk() { _k=$1; shift; env ROOT="$R" KERNDIR="$_k" "$IB" "$@"; }
kd=$R/boot/kernel.btupdate

echo "== a first install"
mkroot
snap > "$T/empty"
expect "-n says what it would do" 0 "made from /boot/kernel" ib -n
check "-n changes nothing" same_as empty
expect "install" 0 "Done" ib
check "kernel folder made" cmp "$kd/kernel" "$R/boot/kernel/kernel"
for m in ng_bluetooth ng_hci ng_l2cap ng_btsocket bthid; do
	check "$m is this project's" cmp "$kd/$m.ko" "$MODS/$m.ko"
done
check "no gamepad driver in the folder" sh -c \
    "[ ! -e '$kd/xbox_btgp.ko' ] && [ ! -e '$kd/ps5dsense_bt.ko' ]"
check "bth does not load xbox_btgp" sh -c \
    "! grep -q '^required_modules=.*xbox_btgp' '$R/usr/local/etc/rc.d/bth'"
check "ng_ubt is the stock one" cmp "$kd/ng_ubt.ko" /boot/kernel/ng_ubt.ko
check "ubtbcmfw is the stock one" cmp "$kd/ubtbcmfw.ko" /boot/kernel/ubtbcmfw.ko
check "linker.hints made" test -s "$kd/linker.hints"
check "user _bluetooth 27:27" sh -c \
    "pw -R '$R' usershow -n _bluetooth | grep -q '^_bluetooth:\*:27:27:'"
check "group _bluetooth 27" sh -c \
    "pw -R '$R' groupshow -n _bluetooth | grep -q '^_bluetooth:\*:27:'"
check "group bluetooth 28" sh -c \
    "pw -R '$R' groupshow -n bluetooth | grep -q '^bluetooth:\*:28:'"
for f in usr/local/sbin/bluetoothd usr/local/bin/btctl \
    usr/local/etc/rc.d/bth usr/local/share/man/man1/btctl.1 \
    usr/local/share/man/man8/bluetoothd.8 \
    usr/local/etc/syslog.d/bluetoothd.conf \
    usr/local/etc/newsyslog.conf.d/bluetoothd.conf var/log/bluetoothd.log; do
	check "$f there" test -f "$R/$f"
done
check "bth is executable" test -x "$R/usr/local/etc/rc.d/bth"
check "nothing backed up" test ! -e "$R/var/backups/bth"
snap > "$T/one"
expect "second install says all is there" 0 \
    "users: _bluetooth and the group bluetooth already there" ib
check "second install changes nothing" same_as one
check "and runs no install" sh -c \
    "! env ROOT='$R' '$IB' | grep -q '^  install'"

echo "== -u, and a changed file"
expect "-u puts ng_ubt" 0 "ng_ubt.ko: [0-9a-f]{16}" ib -u
check "ng_ubt is this project's" cmp "$kd/ng_ubt.ko" "$MODS/ng_ubt.ko"
check "stock ng_ubt backed up" cmp "$R/var/backups/bth/ng_ubt.ko" \
    /boot/kernel/ng_ubt.ko
expect "without -u it is left" 0 "ng_ubt.ko: this project's, left" ib
expect "-x is gone" 2 "usage" ib -x
cp "$MODS/xbox_btgp.ko" "$kd/xbox_btgp.ko"	# as an earlier -x left it
expect "an earlier -x's xbox_btgp is left" 0 \
    "xbox_btgp.ko: left as it is, from an earlier -x" ib
check "and still there" cmp "$kd/xbox_btgp.ko" "$MODS/xbox_btgp.ko"
chmod u+w "$R/usr/local/bin/btctl"; echo changed > "$R/usr/local/bin/btctl"
expect "a changed file is replaced" 0 "replaces" ib
check "and kept" grep -q changed "$R/var/backups/bth/btctl"

echo "== a FreeBSD update since"
echo "update" >> "$R/boot/kernel/kernel"
expect "noted without -r" 0 "not the same as /boot/kernel/kernel" ib
check "folder kept" cmp "$kd/ng_ubt.ko" "$MODS/ng_ubt.ko"
expect "-r warns of xbox_btgp" 0 "install-gamepads.sh puts it" ib -n -r
expect "-r remakes it, and warns of ng_ubt" 0 "give -u to keep it" ib -r
check "xbox_btgp not kept" test ! -e "$kd/xbox_btgp.ko"
check "kernel now the same" cmp "$kd/kernel" "$R/boot/kernel/kernel"
check "ng_ubt back to stock" cmp "$kd/ng_ubt.ko" /boot/kernel/ng_ubt.ko
check "ng_hci this project's" cmp "$kd/ng_hci.ko" "$MODS/ng_hci.ko"
check "no folder left over" test ! -e "$kd.new"
expect "-r -u keeps ours" 0 "Done" ib -r -u
check "ng_ubt this project's" cmp "$kd/ng_ubt.ko" "$MODS/ng_ubt.ko"
snap > "$T/two"
echo "another kernel" > "$R/boot/kernel/kernel"
snap > "$T/two"
expect "modules for another kernel refused with -r" 1 \
    "not the kernel in /boot/kernel" ib -r
check "and nothing changed" same_as two
cp "$R/boot/kernel/kernel" "$kd/kernel"
snap > "$T/two"
expect "modules for another kernel refused" 1 \
    "not the kernel in .*kernel.btupdate" ib
check "and nothing changed" same_as two

echo "== kernel folders"
mkroot
snap > "$T/empty"
expect "/boot/kernel refused" 1 "give -K" ibk /boot/kernel
expect "/boot/kernel.old refused" 1 "may not be /boot/kernel.old" \
    ibk /boot/kernel.old -K
expect "a folder deeper in /boot refused" 1 "must be a folder in /boot" \
    ibk /boot/a/b
expect "a folder outside /boot refused" 1 "must be a folder in /boot" \
    ibk /var/kernel
expect "-K -r refused" 1 "-r does not apply" ibk /boot/kernel -K -r
check "and nothing changed" same_as empty
expect "-K installs in /boot/kernel" 0 "Done" ibk /boot/kernel -K
check "ng_hci this project's" cmp "$R/boot/kernel/ng_hci.ko" "$MODS/ng_hci.ko"
check "stock ng_hci backed up" cmp "$R/var/backups/bth/ng_hci.ko" \
    /boot/kernel/ng_hci.ko
check "no kernel.btupdate" test ! -e "$kd"
expect "another name" 0 "Done" ibk /boot/kernel.bt2
check "made" cmp "$R/boot/kernel.bt2/bthid.ko" "$MODS/bthid.ko"
mkdir "$R/boot/notakernel"
expect "a folder with no kernel refused" 1 "has no kernel" \
    ibk /boot/notakernel

echo "== users"
mkroot
pw -R "$R" useradd someone -u 27 -s /usr/sbin/nologin
snap > "$T/empty"
expect "uid 27 taken: refused" 1 "number 27 is taken by someone" ib
check "and nothing changed" same_as empty
mkroot
pw -R "$R" groupadd others -g 28
snap > "$T/empty"
expect "gid 28 taken: refused" 1 "number 28 is taken by others" ib
check "and nothing changed" same_as empty
mkroot
pw -R "$R" groupadd bluetooth -g 1028
expect "bluetooth as another number: used, noted" 0 \
    "group bluetooth is there as 1028" ib

rb() { env ROOT="$R" "$RB" "$@"; }
rbk() { _k=$1; shift; env ROOT="$R" KERNDIR="$_k" "$RB" "$@"; }
local_files="usr/local/sbin/bluetoothd usr/local/bin/btctl
    usr/local/etc/rc.d/bth usr/local/share/man/man1/btctl.1
    usr/local/share/man/man8/bluetoothd.8
    usr/local/etc/syslog.d/bluetoothd.conf
    usr/local/etc/newsyslog.conf.d/bluetoothd.conf"

echo "== removal"
mkroot
cp "$R/etc/master.passwd" "$T/master.passwd"
cp "$R/etc/group" "$T/group"
expect "install" 0 "Done" ib
mkdir -p "$R/var/db/bluetooth"
echo saved > "$R/var/db/bluetooth/devices"
printf 'bth_enable="YES"\nbth_btctl="/x"\n' > "$R/etc/rc.conf"
snap > "$T/three"
expect "refused while bth is enabled" 1 "bth is still enabled" rb
check "and nothing changed" same_as three
sysrc -f "$R/etc/rc.conf" bth_enable=NO > /dev/null
snap > "$T/three"
expect "-n says what it would do" 0 "rm -f .*/btctl" rb -n
check "-n changes nothing" same_as three
expect "remove" 0 "service syslogd reload" rb
for f in $local_files; do
	check "$f gone" test ! -e "$R/$f"
done
check "rc.conf has no bth_ left" sh -c "! grep -q bth_ '$R/etc/rc.conf'"
check "kernel folder kept" cmp "$kd/ng_hci.ko" "$MODS/ng_hci.ko"
check "user kept" pw -R "$R" usershow -n _bluetooth
check "saved devices kept" test -s "$R/var/db/bluetooth/devices"
check "log file kept" test -f "$R/var/log/bluetoothd.log"
snap > "$T/three"
expect "second removal finds nothing" 0 "btctl: not there" rb
check "and changes nothing" same_as three
printf 'kernel="kernel.btupdate"\n' > "$R/boot/loader.conf"
snap > "$T/three"
expect "-k refused while loader.conf names it" 1 "loader.conf names" rb -k
check "and nothing changed" same_as three
rm "$R/boot/loader.conf"
expect "-k -U removes the folder and users" 0 "groupdel -n bluetooth" rb -k -U
check "kernel folder gone" test ! -e "$kd"
check "user gone" sh -c "! pw -R '$R' usershow -n _bluetooth"
check "group _bluetooth gone" sh -c "! pw -R '$R' groupshow -n _bluetooth"
check "group bluetooth gone" sh -c "! pw -R '$R' groupshow -n bluetooth"
check "master.passwd as before" cmp "$R/etc/master.passwd" "$T/master.passwd"
check "group as before" cmp "$R/etc/group" "$T/group"
check "/boot/kernel untouched" cmp "$R/boot/kernel/ng_hci.ko" \
    /boot/kernel/ng_hci.ko
snap > "$T/three"
expect "and again changes nothing" 0 "not there" rb -k -U
check "nothing changed" same_as three

echo "== removal from /boot/kernel"
mkroot
expect "-K install" 0 "Done" ibk /boot/kernel -K
cp "$MODS/xbox_btgp.ko" "$R/boot/kernel/"	# as an earlier -K -x left it
snap > "$T/four"
expect "refused without -K" 1 "give -K" rbk /boot/kernel
expect "-K -k refused" 1 "-k does not apply" rbk /boot/kernel -K -k
check "and nothing changed" same_as four
expect "-K puts the stock modules back" 0 "kldxref" rbk /boot/kernel -K
for m in ng_bluetooth ng_hci ng_l2cap ng_btsocket ng_ubt; do
	check "$m stock" cmp "$R/boot/kernel/$m.ko" /boot/kernel/$m.ko
done
check "bthid gone" test ! -e "$R/boot/kernel/bthid.ko"
check "xbox_btgp gone" test ! -e "$R/boot/kernel/xbox_btgp.ko"

echo "== no modules built (task F13)"
# As build.sh leaves obj/ when it could not build the modules: no
# obj/modules.  Put back on exit, whatever happens.
mv "$MODS" "$T/modules.keep"
trap 'mv "$T/modules.keep" "$MODS" 2> /dev/null; chmod -R u+w "$T" 2> /dev/null; rm -rf "$T"' EXIT
mkroot
snap > "$T/nomods"
expect "-u refused" 1 "-u: no modules are built" ib -u
expect "-r refused" 1 "-r: no modules are built" ib -r
check "and nothing changed" same_as nomods
expect "-n: no kernel folder, saying so" 0 "none built, so no kernel folder" ib -n
expect "installs the rest, says the modules are missing" 0 \
    "Done, without the kernel modules.*by hand" ib
check "no kernel folder" test ! -e "$kd"
check "bluetoothd installed" test -x "$R/usr/local/sbin/bluetoothd"
check "rc.d/bth installed" test -x "$R/usr/local/etc/rc.d/bth"
check "user _bluetooth made" sh -c "pw -R '$R' usershow -n _bluetooth > /dev/null"
mv "$T/modules.keep" "$MODS"
expect "then with the modules: the full install" 0 "Done. Start bth" ib
check "and the kernel folder made" test -f "$kd/ng_hci.ko"

echo "== root"
expect "install refused without ROOT, -n or root" 1 "run as root" "$IB"
expect "removal refused without ROOT, -n or root" 1 "run as root" "$RB"

summary
