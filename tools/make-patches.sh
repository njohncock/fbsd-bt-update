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
# Write this project's kernel changes as patch files, for those who patch
# and build FreeBSD's source themselves (task F12).  As an ordinary user;
# builds and installs nothing, and changes nothing in freebsd/.
#
# usage: tools/make-patches.sh [-n] [-y]
#
#   -n	Only say what would be fetched, if anything.
#   -y	Fetch without asking, when the main commit is needed and not here.
#
# Output, in obj/patches/:
#
#   bt-update-main.patch	against FreeBSD main at S1, the commit this
#				project's copies were taken from (D48): only
#				this project's changes
#   bt-update-<release>.patch	against the running kernel's own source, as
#				chosen by tools/get-source.sh (obj/source):
#				this project's changes and main's changes to
#				the same files since that release
#
# Both are diff -ruN with a/ and b/ prefixes, for patch -p1 or git apply
# at the top of a source tree, with no time stamps, so that the same
# files give the same patch.  Each starts with a few lines saying what it
# is against.
#
# The main commit is read from MAIN (../freebsd-src beside this
# repository, any clone holding the commit) with git archive, whatever
# is checked out there.  If MAIN does not have it, only the files below
# are fetched from GIT_URL into obj/patches/.main, after saying so and
# asking.  The release's source is read from the tree in obj/source; if
# that tree has no share/ (FreeBSD-src-sys has only sys/), the manual
# pages are left out of the release patch, and its header says so.
#

set -eu

REPO=$(cd "$(dirname "$0")/.." && pwd)
. "$REPO/tools/source.sh"
OUT=$REPO/obj/patches
MAIN=${MAIN:-$(cd "$REPO/.." && pwd)/freebsd-src}
GIT_URL=${GIT_URL:-https://git.FreeBSD.org/src.git}
S1=eda7715f4ff00735ca7371708a17d95d54c406dd
S1_DATE=2026-12-22
FETCH_DL="about 20 MiB"
PATHS="sys/netgraph/bluetooth sys/dev/hid/bthid.c sys/dev/hid/bthid.h
    sys/modules/netgraph/bluetooth sys/modules/hid/bthid
    share/man/man4/ng_hci.4 share/man/man4/ng_btsocket.4"
USAGE="usage: $0 [-n] [-y]"

dry=false yes=false
while getopts ny opt; do
	case $opt in
	n) dry=true ;;
	y) yes=true ;;
	*) echo "$USAGE" >&2; exit 2 ;;
	esac
done
shift $((OPTIND - 1))
[ $# -eq 0 ] || { echo "$USAGE" >&2; exit 2; }

die() {
	echo "make-patches: $*" >&2
	exit 1
}
say() {
	echo "make-patches: $*" >&2
}

[ "$(id -u)" -ne 0 ] || die "do not run as root"
src_chosen "$REPO/obj/source" ||
    die "$SRC_WHY (run tools/get-source.sh first)"
release=$(uname -r | sed 's/-.*//')

has_s1() {
	git -C "$1" cat-file -e "$S1^{commit}" 2> /dev/null
}

# --- Where main's files come from

if has_s1 "$MAIN"; then
	mainrepo=$MAIN
elif has_s1 "$OUT/.main"; then
	mainrepo=$OUT/.main
else
	say "not using $MAIN: it does not have commit $S1"
	cat >&2 <<-MSG

	The patch against main needs FreeBSD's files at the commit this
	project's copies were taken from, $S1
	($S1_DATE).  Only those files are fetched:

	  from:      $GIT_URL, by git
	  download:  $FETCH_DL
	  into:      $OUT/.main

	MSG
	$dry && die "-n: nothing fetched"
	command -v git > /dev/null || die "git is needed: pkg install git"
	if ! $yes; then
		[ -t 0 ] || die "not asked on a terminal: add -y to fetch"
		printf 'Fetch it? [y/N] '
		read -r answer
		case $answer in
		[yY]|[yY][eE][sS]) ;;
		*) die "nothing fetched" ;;
		esac
	fi
	rm -rf "$OUT/.main"
	mkdir -p "$OUT/.main"
	git -C "$OUT/.main" init -q
	git -C "$OUT/.main" remote add origin "$GIT_URL"
	# shellcheck disable=SC2086
	git -C "$OUT/.main" sparse-checkout set --no-cone $PATHS
	say "fetching main at ${S1%"${S1#????????????}"}"
	git -C "$OUT/.main" fetch -q --depth 1 --filter=blob:none origin "$S1" ||
	    die "git fetch of $S1 failed"
	git -C "$OUT/.main" -c advice.detachedHead=false checkout -q "$S1" ||
	    die "git checkout of $S1 failed"
	mainrepo=$OUT/.main
fi
$dry && { say "-n: main's files are in $mainrepo; nothing written"; exit 0; }

W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT

# --- The two bases, and ours

mkdir -p "$W/main/a" "$W/rel/a" "$W/ours"
# Only the paths main has: the new ones (bthid) would make git archive
# refuse the lot.
have=
for p in $PATHS; do
	[ -n "$(git -C "$mainrepo" ls-tree --name-only "$S1" -- "$p")" ] &&
	    have="$have $p"
done
# shellcheck disable=SC2086
git -C "$mainrepo" archive -o "$W/main.tar" "$S1" $have ||
    die "git archive of $S1 failed in $mainrepo"
tar -x -f "$W/main.tar" -C "$W/main/a"
nomen=false
for p in $PATHS; do
	(cd "$REPO/freebsd" && tar -cf - "$p") | tar -xf - -C "$W/ours"
	if [ ! -d "$BASE/${p%%/*}" ]; then
		nomen=true
		continue
	fi
	[ -e "$BASE/$p" ] || continue
	(cd "$BASE" && tar -cf - "$p") | tar -xf - -C "$W/rel/a"
done
cp -Rp "$W/ours" "$W/main/b"
cp -Rp "$W/ours" "$W/rel/b"
if $nomen; then
	rm -rf "$W/rel/b/share"
fi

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

ours=$(git -C "$REPO" rev-parse --short=12 HEAD)
[ -z "$(git -C "$REPO" status --porcelain -- freebsd)" ] ||
    ours="$ours, with changes not yet committed"
progs="The programs (bluetoothd, btctl, rc.d/bth) are new files, not
patches: build them from this repository with tools/build.sh.  ng_ubt's
one change is a fix for the Intel AX201 adapter, which others do not need."

mkdir -p "$OUT"
main_body=$(diffs "$W/main")
nmain=$(printf '%s\n' "$main_body" | grep -c '^+++ ' || :)
{
	echo "fbsd-bt-update: its kernel changes, for patch -p1 or git apply"
	echo "Against:  FreeBSD main at $S1 ($S1_DATE)"
	echo "From:     fbsd-bt-update at $ours"
	echo "Files:    $nmain"
	echo "$progs"
	echo
	printf '%s\n' "$main_body"
} > "$OUT/bt-update-main.patch"

rel_body=$(diffs "$W/rel")
nrel=$(printf '%s\n' "$rel_body" | grep -c '^+++ ' || :)
nboth=$(cd "$W" && diff -rq main/a rel/a 2> /dev/null | grep -c . || :)
{
	echo "fbsd-bt-update: its kernel changes, for patch -p1 or git apply"
	echo "Against:  FreeBSD $release, $BASE: $SRC_DESC"
	echo "From:     fbsd-bt-update at $ours"
	echo "Files:    $nrel"
	echo "This project's files are copies from FreeBSD main at"
	echo "${S1%"${S1#????????????}"}, so this patch also carries main's changes since"
	echo "$release to them: $nboth of these files differ between main and $release."
	$nomen && echo "The manual pages are left out: $BASE has no share/."
	echo "$progs"
	echo
	printf '%s\n' "$rel_body"
} > "$OUT/bt-update-$release.patch"

for f in "$OUT/bt-update-main.patch" "$OUT/bt-update-$release.patch"; do
	say "$f: $(grep -c '^+++ ' "$f") files, $(wc -l < "$f" | tr -d ' ') lines"
done
