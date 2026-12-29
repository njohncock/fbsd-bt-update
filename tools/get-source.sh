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
# Find, or fetch, the FreeBSD source the kernel modules are built against:
# exactly the source of the running kernel, unchanged, because modules
# built from any other source can crash it (docs/log.md D49, D404).
# Run as an ordinary user.  Changes nothing outside this repository's
# obj/ and the folder it downloads into.
#
# usage: tools/get-source.sh [-n] [-y] [-s dir [-F]]
#
#   -s dir  Use this tree.  Refused if it fails the checks, or if no check
#	    can test it, such as a tree from the installer's "src" option.
#   -F	    With -s: use the tree even so.  The modules may then not match
#	    the kernel, which can crash it.
#   -n	    Only say what would be done; download nothing.
#   -y	    Download without asking.
#
# Without -s, the first of these that passes is used:
#   1. /usr/src: from pkgbase (FreeBSD-src-sys), or a git checkout.
#   2. DEST, by default ../freebsd-src-<release> beside this repository.
#   3. A download into DEST, the smallest that works:
#	- pkgbase: the package FreeBSD-src-sys, kernel source only (88 MiB
#	  for 15.1p8), with the installed /usr/share/mk.  No git needed.
#	- otherwise: sys/ and share/mk at the kernel's commit, by a shallow,
#	  sparse git fetch (about 160 MiB for 15.1).
#	The sizes are said first, and the script asks.  A DEST that this
#	script made and that no longer matches the kernel, after a FreeBSD
#	update, is replaced; one it did not make is never touched.
#
# The choice is written to obj/source for build-modules.sh, which checks
# the tree again before each build (tools/source.sh).
#
# Environment: DEST; GIT_URL (https://git.FreeBSD.org/src.git); for tests,
# ROUTE=pkg or git to choose the download, and PKGFILE, a FreeBSD-src-sys
# package file already on disk, used instead of fetching one.
#

set -eu

REPO=$(cd "$(dirname "$0")/.." && pwd)
. "$REPO/tools/source.sh"

RELEASE=$(uname -r | sed 's/-.*//')
DEST=${DEST:-$(cd "$REPO/.." && pwd)/freebsd-src-$RELEASE}
GIT_URL=${GIT_URL:-https://git.FreeBSD.org/src.git}
RECORD=$REPO/obj/source
# Measured for 15.1 (docs/log.md K406); a guide for other releases.
GIT_DOWNLOAD="about 160 MiB"
GIT_DISK="about 750 MiB"
GIT_DISK_KB=$((750 * 1024))

usage() {
	echo "usage: $0 [-n] [-y] [-s dir [-F]]" >&2
	exit 2
}

die() {
	echo "get-source: $*" >&2
	exit 1
}

say() {
	echo "get-source: $*"
}

dry=false yes=false force=false dir=
while getopts nyFs: opt; do
	case $opt in
	n) dry=true ;;
	y) yes=true ;;
	F) force=true ;;
	s) dir=$OPTARG ;;
	*) usage ;;
	esac
done
shift $((OPTIND - 1))
[ $# -eq 0 ] || usage
$force && [ -z "$dir" ] && usage
[ "$(id -u)" -ne 0 ] || die "run as an ordinary user, not root"
[ -n "$(src_kernel_commit)" ] ||
    die "cannot find the kernel's commit in uname -v: $(uname -v)"

record() {
	$dry && return 0
	mkdir -p "$REPO/obj"
	printf 'dir=%s\nforce=%s\n' "$(cd "$1" && pwd -P)" "$2" > "$RECORD"
	say "build-modules.sh will use it (obj/source)"
}

# A tree named with -s
if [ -n "$dir" ]; then
	[ -d "$dir" ] || die "$dir is not a folder"
	if src_check "$dir"; then
		say "using $dir: $SRC_DESC"
		record "$dir" 0
		exit 0
	fi
	$force || die "not using $dir: $SRC_WHY." \
	    "Modules built from a source that is not the running kernel's" \
	    "can crash it; add -F to use it even so"
	say "WARNING: using $dir although it fails the checks: $SRC_WHY."
	say "WARNING: the modules may not match the running kernel," \
	    "and loading them may crash it."
	record "$dir" 1
	exit 0
fi

# Trees already here
for d in /usr/src "$DEST"; do
	[ -d "$d" ] || { say "not using $d: not there"; continue; }
	if src_check "$d"; then
		say "using $d: $SRC_DESC"
		record "$d" 0
		exit 0
	fi
	say "not using $d: $SRC_WHY"
done

ours=false
if [ -e "$DEST" ]; then
	[ -f "$DEST/.get-source" ] || [ -f "$DEST/.git/get-source" ] ||
	    die "$DEST is there but was not made by this script, so it is" \
	    "left alone: remove it, set DEST to another folder, or use -s"
	ours=true
fi

# Choose the download.
route=${ROUTE:-}
pkgwhy=
if [ -z "$route" ] || [ "$route" = pkg ]; then
	if src_kernel_pkg; then
		PKG=FreeBSD-src-sys-$KPKG_VER
		if [ -n "${PKGFILE:-}" ]; then
			pkg_dl="none (PKGFILE)"
			route=pkg
		else
			# Run with nothing to answer, pkg fetch says the size
			# and fetches nothing.
			tmp=$(mktemp -d)
			out=$(pkg fetch -U -r "$KPKG_REPO" -o "$tmp" "$PKG" \
			    < /dev/null 2>&1) || true
			rm -rf "$tmp"
			pkg_dl=$(echo "$out" | sed -n 's/^\(.*\) to be downloaded\.$/\1/p')
			if [ -n "$pkg_dl" ]; then
				route=pkg
			else
				pkgwhy="$PKG is not in the $KPKG_REPO repository's list"
				pkgwhy="$pkgwhy (only the newest version is kept there)"
			fi
		fi
	else
		pkgwhy=$SRC_WHY
	fi
	if [ "$route" = pkg ]; then
		pkg_disk=$(pkg rquery -U -r "$KPKG_REPO" %sh "$PKG" 2> /dev/null) ||
		    pkg_disk=
		pkg_disk_kb=$(( $(pkg rquery -U -r "$KPKG_REPO" %sb "$PKG" \
		    2> /dev/null || echo 0) / 1024 ))
	fi
fi
if [ -z "$route" ] || [ "$route" = git ]; then
	[ -z "$pkgwhy" ] || say "not using a package: $pkgwhy"
	route=git
	command -v git > /dev/null 2>&1 ||
	    die "the source has to be fetched with git, which is not" \
	    "installed: pkg install git (as root), then run this again"
fi
[ "$route" = pkg ] || [ "$route" = git ] || die "ROUTE must be pkg or git"

# Say what, from where, how much and why; then ask.
parent=$(dirname "$DEST")
[ -d "$parent" ] || die "$parent is not there"
free_kb=$(df -k "$parent" | awk 'NR == 2 { print $4 }')
echo
echo "The kernel modules have to be built from exactly the source of the"
echo "running kernel, $(uname -v | awk '{ print $2, $3 }'), or they may crash it."
echo "No usable copy of it is on this machine, so it has to be downloaded:"
echo
if [ "$route" = pkg ]; then
	need_kb=$pkg_disk_kb
	echo "  what:      $PKG, the kernel source (sys/) only"
	echo "  from:      the $KPKG_REPO package repository, checked by pkg"
	echo "  download:  $pkg_dl"
	echo "  disk:      ${pkg_disk:-unknown}, in $DEST"
	echo "             (and the download, until it is unpacked)"
else
	need_kb=$GIT_DISK_KB
	echo "  what:      sys/ and share/mk at commit $(src_kernel_commit)" \
	    "($(src_kernel_branch))"
	echo "  from:      $GIT_URL, by git"
	echo "  download:  $GIT_DOWNLOAD (measured for 15.1)"
	echo "  disk:      $GIT_DISK, in $DEST"
fi
$ours && echo "  replaces:  $DEST, made by this script for another kernel"
echo "  free:      $((free_kb / 1024)) MiB in $parent"
echo
[ "$free_kb" -gt "$need_kb" ] || die "not enough free space in $parent"
if $dry; then
	say "-n: nothing downloaded"
	exit 0
fi
if ! $yes; then
	[ -t 0 ] || die "not asked on a terminal: add -y to download"
	printf 'Download it? [y/N] '
	read -r answer
	case $answer in
	[yY]|[yY][eE][sS]) ;;
	*) die "nothing downloaded" ;;
	esac
fi

new=$DEST.new
rm -rf "$new"
mkdir "$new"
trap 'rm -rf "$new"' EXIT

if [ "$route" = pkg ]; then
	file=${PKGFILE:-}
	if [ -z "$file" ]; then
		pkg fetch -U -y -q -r "$KPKG_REPO" -o "$new/.fetch" "$PKG" ||
		    die "pkg fetch $PKG failed"
		file=$(find "$new/.fetch" -name "$PKG*.pkg" | head -1)
	fi
	[ -n "$file" ] && [ -f "$file" ] || die "no package file for $PKG"
	[ "$(pkg query -F "$file" '%n-%v')" = "$PKG" ] ||
	    die "$file is not $PKG"
	say "unpacking $PKG"
	tar -xf "$file" -C "$new" --strip-components 3 /usr/src/sys ||
	    die "unpacking $file failed"
	# "path 1$sum" for each file; the sum of a link is of its target.
	pkg query -F "$file" '%Fp %Fs' | awk '
	    { sub(/^\/usr\/src\//, "", $1); sub(/^1\$/, "", $2); print $2, $1 }' |
	    while read -r sum path; do
		if [ -L "$new/$path" ]; then
			echo "$sum $path" >&3
		else
			echo "$sum  $path"
		fi
	done > "$new/.sums" 3> "$new/.links"
	rm -rf "$new/.fetch"
	printf 'kind=pkg\nname=FreeBSD-src-sys\nversion=%s\n' "$KPKG_VER" \
	    > "$new/.get-source"
else
	kern=$(src_kernel_commit)
	branch=$(src_kernel_branch)
	git -C "$new" init -q
	git -C "$new" remote add origin "$GIT_URL"
	git -C "$new" sparse-checkout set sys share/mk
	# Only the full commit can be fetched: the branch's head, or else
	# found among its recent commits, fetched without their files.
	full=$(git ls-remote "$GIT_URL" "refs/heads/$branch" | awk '{ print $1 }')
	case "$full" in
	"$kern"*) ;;
	*)	full=
		for depth in 100 1000 10000; do
			git -C "$new" fetch -q --filter=tree:0 --depth "$depth" \
			    origin "$branch" || die "git fetch of $branch failed"
			full=$(git -C "$new" rev-parse -q --verify \
			    "$kern^{commit}") && break
			full=
		done
		[ -n "$full" ] || die "commit $kern not found on $branch" ;;
	esac
	say "fetching sys and share/mk at $kern"
	git -C "$new" fetch -q --depth 1 --filter=blob:none origin "$full" ||
	    die "git fetch of $kern failed"
	git -C "$new" -c advice.detachedHead=false checkout -q "$full" ||
	    die "git checkout of $kern failed"
	printf 'kind=git\n' > "$new/.git/get-source"
fi

src_check "$new" || die "the download fails its own check: $SRC_WHY"
rm -rf "$DEST"
mv "$new" "$DEST"
trap - EXIT
src_check "$DEST" || die "$DEST fails its check after the move: $SRC_WHY"
say "using $DEST: $SRC_DESC, $(du -sh "$DEST" | cut -f1)"
record "$DEST" 0
