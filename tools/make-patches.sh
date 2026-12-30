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
# Write this project's kernel changes as patch files, one for each FreeBSD
# version it offers them for, for those who patch and build FreeBSD's
# source themselves (task F12, D419, D422).  As an ordinary user; builds
# and installs nothing, and changes nothing in freebsd/.
#
# usage: tools/make-patches.sh [-n] [-y] [-l] [-x name dir]
#
#   -n	Only say what would be fetched, if anything.
#   -y	Fetch without asking.
#   -l	Only list each base: its name, commit and the clone it is read
#	from (for the tests); fetches nothing.
#   -x	Only write base name's files into dir (for the tests).
#
# Output, in patches/ (OUT may be set):
#
#   bt-update-16-current-<commit>.patch
#	against FreeBSD main at the commit in BASES below, which these
#	files have been brought up to (S1, D48; S1c, K424): only this
#	project's changes
#   bt-update-15.1.patch, bt-update-15.2.patch
#	against each release's branch at the commit in BASES below: this
#	project's changes, and main's changes to the same files since
#	that release
#
# Each is diff -ruN with a/ and b/ prefixes, for patch -p1 or git apply at
# the top of a source tree, with no time stamps or commit of this
# repository, so the same files always give the same patch; a new file
# starts from /dev/null.  Each starts with a few lines saying what it is
# against.
#
# A base's files are read one by one (git ls-tree, git cat-file) from the
# first clone that has its commit, whatever is checked out there, with
# lazy fetching off (GIT_NO_LAZY_FETCH): git archive in a clone fetched
# without its files asks the server for every file of the tree.  The
# clones: the clones named in SEARCH
# (../freebsd-src and ../freebsd-src-<release> beside this repository by
# default), then obj/patch-bases/<name>.  Missing ones are fetched there
# from GIT_URL, only the paths below, after saying so and asking.
#

set -eu

REPO=$(cd "$(dirname "$0")/.." && pwd)
OUT=${OUT:-$REPO/patches}
CACHE=$REPO/obj/patch-bases
UP=$(cd "$REPO/.." && pwd)
SEARCH=${SEARCH:-"$UP/freebsd-src $UP/freebsd-src-15.1 $UP/freebsd-src-15.2"}
GIT_URL=${GIT_URL:-https://git.FreeBSD.org/src.git}
FETCH_DL="about 17 MiB"
PATHS="sys/netgraph/bluetooth sys/dev/hid/bthid.c sys/dev/hid/bthid.h
    sys/modules/netgraph/bluetooth sys/modules/hid/bthid
    share/man/man4/ng_hci.4 share/man/man4/ng_btsocket.4"
# The optional drivers, for the Xbox Wireless Controller (task G6b, D465)
# and the DualSense (task G7f): new files only, so one patch each fits
# every base
XPATHS="sys/dev/hid/xbox_btgp.c sys/modules/hid/xbox_btgp"
PPATHS="sys/dev/hid/ps5dsense_bt.c sys/modules/hid/ps5dsense_bt"
# name commit date branch; the first is main, whose files ours are as of
# that commit plus this project's changes: when main changes them, bring
# freebsd/ up to it and move this commit with it
BASES="16-current b90ebb89476cad22dcffd4c3153f7188edfeb43c 2026-12-30 main
15.1 3eb35a58c777061124012cd868fda7e47771c022 2026-12-02 releng/15.1
15.2 188a89823921121b43c933fdee8060a1775d8dab 2026-12-11 releng/15.2"
USAGE="usage: $0 [-n] [-y] [-l] [-x name dir]"
export GIT_NO_LAZY_FETCH=1

dry=false yes=false list=false extract=
while getopts nylx: opt; do
	case $opt in
	n) dry=true ;;
	y) yes=true ;;
	l) list=true ;;
	x) extract=$OPTARG ;;
	*) echo "$USAGE" >&2; exit 2 ;;
	esac
done
shift $((OPTIND - 1))
if [ -n "$extract" ]; then
	[ $# -eq 1 ] || { echo "$USAGE" >&2; exit 2; }
	xdir=$1
else
	[ $# -eq 0 ] || { echo "$USAGE" >&2; exit 2; }
fi

die() {
	echo "make-patches: $*" >&2
	exit 1
}
say() {
	echo "make-patches: $*" >&2
}
short() {
	echo "$1" | cut -c1-12
}

[ "$(id -u)" -ne 0 ] || die "do not run as root"

# find_repo name commit: the first clone holding the commit, or nothing
find_repo() {
	for _r in $SEARCH "$CACHE/$1"; do
		if git -C "$_r" cat-file -e "$2^{commit}" 2> /dev/null; then
			echo "$_r"
			return
		fi
	done
}

# --- Where each base comes from

missing=
echo "$BASES" | while read -r name commit date branch; do
	r=$(find_repo "$name" "$commit")
	if $list; then
		echo "$name $commit ${r:--}"
	fi
done
$list && exit 0

# read_base repo commit dir: the patched paths at the commit into dir,
# file by file
read_base() {
	# shellcheck disable=SC2086
	git -C "$1" ls-tree -r "$2" -- $PATHS > "$3.list" ||
	    die "git ls-tree of $2 failed in $1"
	while read -r _mode _type _sha _path; do
		[ "$_type" = blob ] || die "$_path in $2 is a $_type"
		mkdir -p "$3/$(dirname "$_path")"
		case $_mode in
		120000) ln -s "$(git -C "$1" cat-file blob "$_sha")" "$3/$_path" ;;
		*) git -C "$1" cat-file blob "$_sha" > "$3/$_path" ||
			die "$_path is not in $1: fetch it again" ;;
		esac
	done < "$3.list"
	rm "$3.list"
}

if [ -n "$extract" ]; then
	line=$(echo "$BASES" | awk -v n="$extract" '$1 == n')
	[ -n "$line" ] || die "no base $extract"
	set -- $line
	r=$(find_repo "$1" "$2")
	[ -n "$r" ] || die "no clone has $2"
	mkdir -p "$xdir"
	read_base "$r" "$2" "$xdir"
	exit 0
fi
missing=$(echo "$BASES" | while read -r name commit date branch; do
	[ -n "$(find_repo "$name" "$commit")" ] || echo "$name"
done)

if [ -n "$missing" ]; then
	{
		echo
		echo "The patches need FreeBSD's files at the commits they are made"
		echo "against.  These are not in any clone here, so only the patched"
		echo "files are fetched, from $GIT_URL by git:"
		echo
		echo "$BASES" | while read -r name commit date branch; do
			case " $(echo $missing) " in
			*" $name "*) echo "  $name: $branch at $(short "$commit")," \
			    "$FETCH_DL, into $CACHE/$name" ;;
			esac
		done
		echo
	} >&2
	$dry && die "-n: nothing fetched"
	command -v git > /dev/null || die "git is needed: pkg install git"
	if ! $yes; then
		[ -t 0 ] || die "not asked on a terminal: add -y to fetch"
		printf 'Fetch them? [y/N] '
		read -r answer
		case $answer in
		[yY]|[yY][eE][sS]) ;;
		*) die "nothing fetched" ;;
		esac
	fi
	echo "$BASES" | while read -r name commit date branch; do
		case " $(echo $missing) " in
		*" $name "*) ;;
		*) continue ;;
		esac
		g=$CACHE/$name
		rm -rf "$g"
		mkdir -p "$g"
		git -C "$g" init -q
		git -C "$g" remote add origin "$GIT_URL"
		# shellcheck disable=SC2086
		git -C "$g" sparse-checkout set --no-cone $PATHS
		say "fetching $branch at $(short "$commit")"
		if ! git -C "$g" fetch -q --depth 1 --filter=blob:none origin \
		    "$commit"; then
			rm -rf "$g"
			die "git fetch of $commit failed"
		fi
		# The checkout fetches the files of the sparse paths only, so
		# lazy fetching is allowed for it alone
		if ! GIT_NO_LAZY_FETCH=0 git -C "$g" -c advice.detachedHead=false \
		    checkout -q "$commit"; then
			rm -rf "$g"
			die "git checkout of $commit failed"
		fi
	done
fi
$dry && { say "-n: every base is here; nothing written"; exit 0; }

W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT

# --- The patches

mkdir -p "$W/ours"
for p in $PATHS; do
	(cd "$REPO/freebsd" && tar -cf - "$p") | tar -xf - -C "$W/ours"
done

# base name commit: the base's files at the commit into $W/name/a, and
# ours into $W/name/b
base() {
	_r=$(find_repo "$1" "$2")
	[ -n "$_r" ] || die "no clone has $2"
	mkdir -p "$W/$1/a"
	read_base "$_r" "$2" "$W/$1/a"
	cp -Rp "$W/ours" "$W/$1/b"
}

# diffs dir: the patch body of dir/a against dir/b, with a new file's
# "from" as /dev/null, which git apply needs to make it.
diffs() {
	(cd "$1/b" && find . -type f | sed 's|^\./||' | sort) |
	    while read -r _f; do
		[ -e "$1/a/$_f" ] || echo "--- a/$_f"
	    done > "$1/new"
	(cd "$1" && diff -ruN a b) |
	    sed -E -e '/^diff -ruN /d' -e 's/^((---|\+\+\+) [^	]*)	.*/\1/' |
	    awk -v list="$1/new" '
		BEGIN { while ((getline l < list) > 0) isnew[l] = 1 }
		($0 in isnew) { print "--- /dev/null"; next }
		{ print }'
}

progs="The programs (bluetoothd, btctl, rc.d/bth) are new files, not
patches: build them from this project with tools/build.sh.  ng_ubt's one
change is a fix for the Intel AX201 adapter, which others do not need."

mkdir -p "$OUT"
mainname= maincommit=
echo "$BASES" > "$W/bases"
while read -r name commit date branch; do
	base "$name" "$commit"
	body=$(diffs "$W/$name")
	n=$(printf '%s\n' "$body" | grep -c '^+++ ' || :)
	if [ -z "$mainname" ]; then
		mainname=$name maincommit=$commit
		f=$OUT/bt-update-$name-$(short "$commit").patch
		{
			echo "fbsd-bt-update: its kernel changes, for patch -p1 or git apply"
			echo "Against:  FreeBSD $branch ($name) at $commit ($date)"
			echo "Files:    $n"
			echo "Only this project's changes: its files are this commit's,"
			echo "changed.  Later commits to main may need the patch to"
			echo "apply with an offset, or not at all."
			echo "$progs"
			echo
			printf '%s\n' "$body"
		} > "$f"
	else
		both=$(cd "$W" && diff -rq "$mainname/a" "$name/a" 2> /dev/null |
		    grep -c . || :)
		f=$OUT/bt-update-$name.patch
		{
			echo "fbsd-bt-update: its kernel changes, for patch -p1 or git apply"
			echo "Against:  FreeBSD $branch at $commit ($date)"
			echo "Files:    $n"
			echo "This project's files are FreeBSD main's at"
			echo "$(short "$maincommit"), so this patch also carries main's changes"
			echo "to them since $name: $both of these files differ between"
			echo "main and $name."
			echo "$progs"
			echo
			printf '%s\n' "$body"
		} > "$f"
	fi
	say "$f: $n files, $(wc -l < "$f" | tr -d ' ') lines"
done < "$W/bases"

# An optional driver: against nothing, so the same for every base.
# optional name paths description-line...
optional() {
	name=$1 paths=$2
	shift 2
	mkdir -p "$W/$name/a" "$W/$name/b"
	for p in $paths; do
		(cd "$REPO/freebsd" && tar -cf - "$p") |
		    tar -xf - -C "$W/$name/b"
	done
	body=$(diffs "$W/$name")
	n=$(printf '%s\n' "$body" | grep -c '^+++ ' || :)
	f=$OUT/$name.patch
	{
		echo "fbsd-bt-update: $name, an optional driver, for patch -p1 or git apply"
		echo "Against:  any base of bt-update's patches, after that patch (new files only)"
		echo "Files:    $n"
		for l in "$@"; do
			echo "$l"
		done
		echo
		printf '%s\n' "$body"
	} > "$f"
	say "$f: $n files, $(wc -l < "$f" | tr -d ' ') lines"
}
optional xbox_btgp "$XPATHS" \
    "The Xbox Wireless Controller (vendor 0x045e, product 0x0b13) over" \
    "Bluetooth LE, through bthid: its triggers, buttons and d-pad.  Not" \
    "needed by the rest; load it with kld_list=\"xbox_btgp\" in rc.conf."
optional ps5dsense_bt "$PPATHS" \
    "The DualSense (vendor 0x054c, product 0x0ce6) over Classic Bluetooth," \
    "through bthid: ps5dsense's layout, right stick on ABS_RX and ABS_RY." \
    "Not needed by the rest; load it with kld_list=\"ps5dsense_bt\" in rc.conf."
