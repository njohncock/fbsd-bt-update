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
# Find, or fetch, the FreeBSD source this stack is built against: for the
# kernel modules, exactly the source of the running kernel, unchanged,
# because modules built from any other source can crash it (docs/log.md
# D49, D404); for the programs, the source's share/mk, which the installed
# /usr/share/mk does not replace (K409), from the same commit or, from
# packages, the same release (D406).  Run as an ordinary user.  Changes
# nothing outside this repository's obj/ and the folder it downloads into.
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
# Without -s, the first of these that passes is used, for the kernel
# source and for share/mk each:
#   1. /usr/src: from pkgbase (FreeBSD-src-sys, FreeBSD-src), or a git
#      checkout.
#   2. DEST, by default ../freebsd-src-<release> beside this repository.
#   3. A download into DEST of only what is still missing, the smallest
#      that works (measured for 15.1, K406 and K409):
#	- the kernel source: on pkgbase the package FreeBSD-src-sys (88 MiB);
#	  otherwise sys/ and share/mk by a shallow, sparse git fetch (about
#	  160 MiB), which brings share/mk with it.
#	- share/mk alone: by git (about 16 MiB), or, without git, from the
#	  package FreeBSD-src (127 MiB), of which only share/mk is kept.
#	The sizes are said first, and the script asks.  A DEST that this
#	script made and that no longer matches, after a FreeBSD update, is
#	replaced, keeping any part that still does; one it did not make is
#	never touched.
#
# The choice is written to obj/source for build-modules.sh and build.sh,
# which check it again before each build (tools/source.sh).
#
# Environment: DEST; GIT_URL (https://git.FreeBSD.org/src.git); for tests,
# USRSRC (another folder to look in for /usr/src), ROUTE and MKROUTE (pkg
# or git, to choose the downloads), and PKGFILE and MKPKGFILE, the
# FreeBSD-src-sys and FreeBSD-src package files already on disk, used
# instead of fetching them.
#

set -eu

REPO=$(cd "$(dirname "$0")/.." && pwd)
. "$REPO/tools/source.sh"

RELEASE=$(uname -r | sed 's/-.*//')
DEST=${DEST:-$(cd "$REPO/.." && pwd)/freebsd-src-$RELEASE}
GIT_URL=${GIT_URL:-https://git.FreeBSD.org/src.git}
USRSRC=${USRSRC:-/usr/src}
RECORD=$REPO/obj/source
# Measured for 15.1 (docs/log.md K406, K409); a guide for other releases.
GIT_ALL_DL="about 160 MiB" GIT_ALL_KB=$((750 * 1024))
GIT_MK_DL="about 16 MiB" GIT_MK_KB=$((17 * 1024))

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
if [ -n "$dir" ]; then
	[ -d "$dir" ] || die "$dir is not a folder"
	dir=$(cd "$dir" && pwd -P)
fi

forced=0
record() {
	$dry && return 0
	mkdir -p "$REPO/obj"
	printf 'dir=%s\nmk=%s\nforce=%s\n' "$SYS" "$PMK" "$forced" > "$RECORD"
	say "build-modules.sh and build.sh will use them (obj/source)"
}

# 1. The kernel source
SYS=
if [ -n "$dir" ]; then
	set -- "$dir"
else
	set -- "$USRSRC" "$DEST"
fi
for d in "$@"; do
	[ -d "$d" ] || { say "not using $d: not there"; continue; }
	if src_check "$d"; then
		SYS=$(cd "$d" && pwd -P)
		say "kernel source: $SYS, $SRC_DESC"
		break
	fi
	say "not using $d for the kernel source: $SRC_WHY"
done
if [ -n "$dir" ] && [ -z "$SYS" ]; then
	$force || die "not using $dir. Modules built from a source that is" \
	    "not the running kernel's can crash it; add -F to use it even so"
	say "WARNING: using $dir although it fails the checks."
	say "WARNING: the modules may not match the running kernel," \
	    "and loading them may crash it."
	SYS=$dir forced=1
fi

# 2. share/mk for the programs
PMK=
if [ "$forced" = 1 ] && [ -f "$dir/share/mk/src.opts.mk" ]; then
	PMK=$dir/share/mk
else
	seen=
	for m in ${SYS:+"$SYS/share/mk"} "$USRSRC/share/mk" \
	    "$DEST/share/mk" "$DEST/.mk/share/mk"; do
		[ -d "$m" ] || continue
		m=$(cd "$m" && pwd -P)
		case " $seen " in *" $m "*) continue ;; esac
		seen="$seen $m"
		if src_check_progmk "$m"; then
			PMK=$m
			say "share/mk: $PMK_DESC"
			break
		fi
		say "not using $m for the programs: $SRC_WHY"
	done
fi

if [ -n "$SYS" ] && [ -n "$PMK" ]; then
	record
	exit 0
fi

# 3. What is missing is downloaded into DEST.
ours=false
if [ -e "$DEST" ]; then
	[ -f "$DEST/.get-source" ] || [ -f "$DEST/.git/get-source" ] ||
	    die "$DEST is there but was not made by this script, so it is" \
	    "left alone: remove it, set DEST to another folder, or use -s"
	ours=true
fi
# Parts of DEST still in use are kept.
keep_sys=false keep_mk=false
if $ours; then
	dreal=$(cd "$DEST" && pwd -P)
	[ "$SYS" = "$dreal" ] && keep_sys=true
	case "$PMK" in
	"$dreal"/*) keep_mk=true ;;
	esac
fi

has_git() {
	command -v git > /dev/null 2>&1
}

# pkg_dl name: the download size pkg gives for a package, or nothing.
pkg_dl() {
	_t=$(mktemp -d)
	_o=$(pkg fetch -U -r "$KPKG_REPO" -o "$_t" "$1" < /dev/null 2>&1) || true
	rm -rf "$_t"
	echo "$_o" | sed -n 's/^\(.*\) to be downloaded\.$/\1/p'
}

sys_route= mk_route=
pkgok=false
src_kernel_pkg && pkgok=true || pkgwhy=$SRC_WHY
if [ -z "$SYS" ]; then
	sys_route=${ROUTE:-}
	if [ -z "$sys_route" ] || [ "$sys_route" = pkg ]; then
		if $pkgok; then
			SYSPKG=FreeBSD-src-sys-$KPKG_VER
			if [ -n "${PKGFILE:-}" ]; then
				sys_dl="none (PKGFILE)"
			else
				sys_dl=$(pkg_dl "$SYSPKG")
			fi
			if [ -n "$sys_dl" ]; then
				sys_route=pkg
				# pkg gives the files' own size; their 33,000
				# small files take whole blocks, about a fifth
				# more on disk (K415)
				sys_kb=$(( $(pkg rquery -U -r "$KPKG_REPO" %sb "$SYSPKG" \
				    2> /dev/null || echo 0) / 1024 * 6 / 5 ))
				sys_disk="about $((sys_kb / 1024)) MiB"
			else
				[ "$sys_route" = pkg ] &&
				    die "$SYSPKG is not in the $KPKG_REPO repository's list"
				say "not using a package: $SYSPKG is not in the" \
				    "$KPKG_REPO repository's list (only the newest" \
				    "version is kept there)"
			fi
		else
			[ "$sys_route" = pkg ] && die "no package route: $pkgwhy"
			say "not using a package: $pkgwhy"
		fi
	fi
	if [ "$sys_route" != pkg ]; then
		sys_route=git
		has_git || die "the source has to be fetched with git, which is" \
		    "not installed: pkg install git (as root), then run this again"
	fi
fi
if [ -z "$PMK" ] && [ "$sys_route" != git ]; then
	mk_route=${MKROUTE:-}
	if [ -z "$mk_route" ]; then
		if has_git; then
			mk_route=git
		elif $pkgok; then
			mk_route=pkg
		else
			die "share/mk has to be fetched with git, which is not" \
			    "installed: pkg install git (as root), then run this again"
		fi
	fi
	if [ "$mk_route" = pkg ]; then
		$pkgok || die "no package route: $pkgwhy"
		if [ -n "${MKPKGFILE:-}" ]; then
			mk_dl="none (MKPKGFILE)"
		else
			mk_dl=$(pkg_dl FreeBSD-src)
			[ -n "$mk_dl" ] ||
			    die "FreeBSD-src is not in the $KPKG_REPO repository's list"
		fi
	else
		has_git || die "MKROUTE=git, but git is not installed"
	fi
fi

# Say what, from where, how much and why; then ask.
parent=$(dirname "$DEST")
[ -d "$parent" ] || die "$parent is not there"
free_kb=$(df -k "$parent" | awk 'NR == 2 { print $4 }')
need_kb=0
kern=$(src_kernel_commit)
branch=$(src_kernel_branch)
echo
echo "This stack has to be built from the source of the running kernel,"
echo "$(uname -v | awk '{ print $2, $3 }'): kernel modules built from any other"
echo "source may crash it, and the programs need the source's share/mk."
echo "What is not already on this machine has to be downloaded:"
echo
case $sys_route in
pkg)	need_kb=$((need_kb + sys_kb))
	echo "  kernel source:  $SYSPKG, sys/ only"
	echo "    from:         the $KPKG_REPO package repository, checked by pkg"
	echo "    download:     $sys_dl"
	echo "    disk:         $sys_disk, in $DEST"
	;;
git)	need_kb=$((need_kb + GIT_ALL_KB))
	echo "  kernel source and share/mk:  sys/ and share/mk at commit $kern ($branch)"
	echo "    from:         $GIT_URL, by git"
	echo "    download:     $GIT_ALL_DL"
	echo "    disk:         about $((GIT_ALL_KB / 1024)) MiB, in $DEST"
	;;
esac
case $mk_route in
pkg)	need_kb=$((need_kb + 130 * 1024))
	echo "  share/mk:       from the package FreeBSD-src (all userland source)"
	echo "    from:         the $KPKG_REPO package repository, checked by pkg"
	echo "    download:     $mk_dl, removed once share/mk is taken from it"
	echo "    disk:         about 1 MiB, in $DEST"
	echo "    (with git installed, share/mk would be $GIT_MK_DL instead)"
	;;
git)	need_kb=$((need_kb + GIT_MK_KB))
	echo "  share/mk:       share/mk at commit $kern ($branch)"
	echo "    from:         $GIT_URL, by git"
	echo "    download:     $GIT_MK_DL"
	echo "    disk:         about $((GIT_MK_KB / 1024)) MiB, in $DEST"
	;;
esac
$ours && echo "  replaces:       $DEST, made by this script, keeping what still matches"
echo "  free:           $((free_kb / 1024)) MiB in $parent"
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

# fetch_pkg name file-from-environment: a package file, fetched unless
# given, and checked to be that package.
fetch_pkg() {
	_f=$2
	if [ -z "$_f" ]; then
		pkg fetch -U -y -q -r "$KPKG_REPO" -o "$new/.fetch" "$1" ||
		    die "pkg fetch $1 failed"
		_f=$(find "$new/.fetch" \( -name "$1~*.pkg" -o -name "$1.pkg" \) | head -1)
	fi
	[ -n "$_f" ] && [ -f "$_f" ] || die "no package file for $1"
	echo "$_f"
}

# unpack file prefix sums links: the files under /usr/src/prefix, into
# $new/prefix, with their sums ("path 1$sum"; a link's is of its target).
unpack() {
	tar -xf "$1" -C "$new" --strip-components 3 "/usr/src/$2" ||
	    die "unpacking $2 from $1 failed"
	pkg query -F "$1" '%Fp %Fs' | awk -v p="/usr/src/$2/" '
	    index($1, p) == 1 { sub(/^\/usr\/src\//, "", $1);
	    sub(/^1\$/, "", $2); print $2, $1 }' |
	    while read -r sum path; do
		if [ -L "$new/$path" ]; then
			echo "$sum $path" >&3
		else
			echo "$sum  $path"
		fi
	done > "$new/$3" 3> "$new/$4"
}

# git_fetch dir paths...: a sparse checkout of paths at the kernel's
# commit.  Only a full commit can be fetched: the branch's head, or else
# one found among its recent commits, fetched without their files.
git_fetch() {
	_g=$1
	shift
	mkdir -p "$_g"
	git -C "$_g" init -q
	git -C "$_g" remote add origin "$GIT_URL"
	git -C "$_g" sparse-checkout set "$@"
	_full=$(git ls-remote "$GIT_URL" "refs/heads/$branch" | awk '{ print $1 }')
	case "$_full" in
	"$kern"*) ;;
	*)	_full=
		for _depth in 100 1000 10000; do
			git -C "$_g" fetch -q --filter=tree:0 --depth "$_depth" \
			    origin "$branch" || die "git fetch of $branch failed"
			_full=$(git -C "$_g" rev-parse -q --verify \
			    "$kern^{commit}") && break
			_full=
		done
		[ -n "$_full" ] || die "commit $kern not found on $branch" ;;
	esac
	say "fetching $* at $kern"
	git -C "$_g" fetch -q --depth 1 --filter=blob:none origin "$_full" ||
	    die "git fetch of $kern failed"
	git -C "$_g" -c advice.detachedHead=false checkout -q "$_full" ||
	    die "git checkout of $kern failed"
}

: > "$new/.get-source"
case $sys_route in
pkg)	f=$(fetch_pkg "$SYSPKG" "${PKGFILE:-}")
	[ "$(pkg query -F "$f" '%n-%v')" = "$SYSPKG" ] || die "$f is not $SYSPKG"
	say "unpacking $SYSPKG"
	unpack "$f" sys .sums .links
	printf 'sys=pkg\nsys_version=%s\n' "$KPKG_VER" >> "$new/.get-source"
	;;
git)	rm "$new/.get-source"
	git_fetch "$new" sys share/mk
	printf 'kind=git\n' > "$new/.git/get-source"
	;;
esac
case $mk_route in
pkg)	f=$(fetch_pkg FreeBSD-src "${MKPKGFILE:-}")
	[ "$(pkg query -F "$f" %n)" = FreeBSD-src ] || die "$f is not FreeBSD-src"
	v=$(pkg query -F "$f" %v)
	[ "$(src_release "$v")" = "$(src_release "$KPKG_VER")" ] ||
	    die "FreeBSD-src is $v, the kernel package $KPKG_VER"
	say "taking share/mk from FreeBSD-src $v"
	unpack "$f" share/mk .mk-sums .mk-links
	printf 'mk=pkg\nmk_version=%s\n' "$v" >> "$new/.get-source"
	;;
git)	git_fetch "$new/.mk" share/mk
	printf 'mk=git\n' >> "$new/.get-source"
	;;
esac
rm -rf "$new/.fetch"

# Parts of the old DEST still in use move into the new one.
if $keep_sys; then
	for f in sys .sums .links; do mv "$DEST/$f" "$new/"; done
	grep '^sys' "$DEST/.get-source" >> "$new/.get-source"
fi
if $keep_mk; then
	if [ -d "$DEST/.mk" ]; then
		mv "$DEST/.mk" "$new/"
	else
		mkdir -p "$new/share"
		mv "$DEST/share/mk" "$new/share/"
		mv "$DEST/.mk-sums" "$DEST/.mk-links" "$new/"
	fi
	grep '^mk' "$DEST/.get-source" >> "$new/.get-source"
fi
rm -rf "$DEST"
mv "$new" "$DEST"
trap - EXIT
DEST=$(cd "$DEST" && pwd -P)

if [ -n "$sys_route" ] || $keep_sys; then
	SYS=$DEST
fi
if [ "$sys_route" = git ]; then
	PMK=$DEST/share/mk
elif [ "$mk_route" = git ] || { $keep_mk && [ -d "$DEST/.mk" ]; }; then
	PMK=$DEST/.mk/share/mk
elif [ -n "$mk_route" ] || $keep_mk; then
	PMK=$DEST/share/mk
fi
if [ "$forced" != 1 ]; then
	src_check "$SYS" || die "$SYS fails its check: $SRC_WHY"
	say "kernel source: $SYS, $SRC_DESC"
fi
src_check_progmk "$PMK" || die "$PMK fails its check: $SRC_WHY"
say "share/mk: $PMK_DESC"
say "$DEST: $(du -sh "$DEST" | cut -f1)"
record
