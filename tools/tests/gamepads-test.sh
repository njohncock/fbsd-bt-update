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
# Tests for tools/install-gamepads.sh, as an ordinary user: each run puts
# everything under a scratch root folder (ROOT), with a stand-in
# /boot/kernel/kernel holding the version the modules were built for.
# Needs what tools/build.sh builds in obj/; only reads the system.
#
# usage: tools/tests/gamepads-test.sh
#

set -u

REPO=$(cd "$(dirname "$0")/../.." && pwd)
IG=$REPO/tools/install-gamepads.sh
MODS=$REPO/obj/modules
T=$(mktemp -d)
R=$T/root
md=$R/boot/modules
pass=0 fail=0
trap 'chmod -R u+w "$T" 2> /dev/null; rm -rf "$T"' EXIT

[ "$(id -u)" -ne 0 ] || { echo "run as an ordinary user"; exit 1; }
[ -f "$MODS/KERNEL" ] || { echo "run tools/build.sh first"; exit 1; }

ok() { pass=$((pass + 1)); echo "ok   $*"; }
no() { fail=$((fail + 1)); echo "FAIL $*"; }

# expect name status pattern command...: the exit status, and the
# output matching an extended regular expression.
expect() {
	_n=$1 _st=$2 _pat=$3
	shift 3
	_out=$("$@" < /dev/null 2>&1)
	_got=$?
	if [ "$_got" -eq "$_st" ] && echo "$_out" | grep -Eq -- "$_pat"; then
		ok "$_n"
	else
		no "$_n: status $_got, output:"
		echo "$_out" | sed 's/^/     /'
	fi
}

check() {
	_n=$1
	shift
	if "$@" > /dev/null 2>&1; then ok "$_n"; else no "$_n"; fi
}

snap() {
	(cd "$R" && find . | sort | while read -r f; do
		if [ -f "$f" ]; then
			echo "$f $(stat -f %p "$f") $(sha256 -q "$f")"
		else
			echo "$f $(stat -f %p "$f")"
		fi
	done)
}
same_as() { snap | cmp -s - "$T/$1"; }

ig() { env ROOT="$R" "$IG" "$@"; }

mkroot() {
	chmod -R u+w "$R" 2> /dev/null
	rm -rf "$R"
	mkdir -p "$R/boot/kernel"
	{ echo "stand-in kernel"; cat "$MODS/KERNEL"; } > "$R/boot/kernel/kernel"
}

echo "== install"
mkroot
snap > "$T/empty"
expect "-n says what it would do" 0 "Dry run" ig -n
check "-n changes nothing" same_as empty
expect "an unknown driver refused" 1 "not one of" ig hgame
expect "both by default" 0 "sysrc kld_list[+]=\"xbox_btgp ps5dsense_bt\"" ig
for m in xbox_btgp ps5dsense_bt; do
	check "$m is this project's" cmp "$md/$m.ko" "$MODS/$m.ko"
done
check "linker.hints made" test -s "$md/linker.hints"
check "nothing in the kernel folder" sh -c \
    "[ \$(ls '$R/boot/kernel' | wc -l) -eq 1 ]"
snap > "$T/one"
expect "again: already installed" 0 "already installed" ig
check "and nothing changed" same_as one
check "and no install run" sh -c "! env ROOT='$R' '$IG' | grep -q '^  install'"
chmod u+w "$md/ps5dsense_bt.ko"; echo changed > "$md/ps5dsense_bt.ko"
expect "a changed one is replaced" 0 "replaces" ig ps5dsense_bt
check "with this project's" cmp "$md/ps5dsense_bt.ko" "$MODS/ps5dsense_bt.ko"

echo "== one driver, and a copy in a kernel folder"
mkroot
expect "only ps5dsense_bt" 0 "sysrc kld_list[+]=\"ps5dsense_bt\"" ig ps5dsense_bt
check "ps5dsense_bt there" test -f "$md/ps5dsense_bt.ko"
check "xbox_btgp not" test ! -e "$md/xbox_btgp.ko"
mkdir -p "$R/boot/kernel.btupdate"
cp "$MODS/xbox_btgp.ko" "$R/boot/kernel.btupdate/"
expect "an earlier copy is noted" 0 \
    "kernel.btupdate/xbox_btgp.ko is found before" ig
check "and left" test -f "$R/boot/kernel.btupdate/xbox_btgp.ko"

echo "== built for another kernel"
mkroot
echo "stand-in kernel, another version" > "$R/boot/kernel/kernel"
expect "refused" 1 "were built for" ig
check "and nothing put" test ! -e "$md"

echo "== removal"
mkroot
ig > /dev/null 2>&1
snap > "$T/two"
expect "-r -n" 0 "removed" ig -r -n
check "changes nothing" same_as two
expect "-r one" 0 "xbox_btgp.ko: removed" ig -r xbox_btgp
check "xbox_btgp gone" test ! -e "$md/xbox_btgp.ko"
check "ps5dsense_bt kept" test -f "$md/ps5dsense_bt.ko"
expect "-r the rest" 0 "xbox_btgp.ko: not there" ig -r
check "ps5dsense_bt gone" test ! -e "$md/ps5dsense_bt.ko"

echo "== root"
expect "refused without ROOT, -n or root" 1 "run as root" "$IG"

echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
