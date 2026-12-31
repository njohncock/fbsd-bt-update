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
# Checks that a FreeBSD source tree is exactly the source of the running
# kernel, unchanged (docs/log.md D49, D404).  Read by tools/get-source.sh
# and tools/build-modules.sh with ".", not run.
#
# A tree passes one of three checks:
#
#   git	A git checkout at the commit uname -v names, with no changes.
#   pkg	/usr/src from pkgbase: FreeBSD-src-sys at the version of the
#	package that installed the running kernel, and "pkg check -s"
#	finding no changed file in it.
#   pkgtree A tree get-source.sh made from that same package, checked
#	against the checksums the package records for each file.
#
# src_check sets SRC_KIND (git, pkg or pkgtree), SRC_DESC (one line saying
# what it is) and SRC_MK (the share/mk to build the modules with), or
# returns 1 with the reasons in SRC_WHY.  The pkg checks use the installed
# /usr/share/mk, itself checked against its package: the modules built
# with it are the same, byte for byte, as with the source's own share/mk
# (K406).
#
# The programs need the source's share/mk (src.opts.mk, K409).
# src_check_progmk checks one: in a git checkout at the kernel's commit;
# /usr/src/share/mk from the package FreeBSD-src; or one get-source.sh
# unpacked from that package.  From packages, the same release is enough,
# at any patch level (D406): pkg keeps an unchanged package's old version.
#
# src_chosen reads what get-source.sh chose, obj/source, and checks both.
#
# Not detected: files added to a pkg or pkgtree tree that no package
# lists ("pkg check -s" does not see them either).
#

why() {
	SRC_WHY="$*"
}

# git, for a tree owned by root, such as /usr/src, as well as by the
# user: git refuses other users' trees unless told to trust them
# (safe.directory), since a tree's own settings can run commands.
src_git() {
	_g=$1
	shift
	if [ "$(stat -f %u "$_g")" -eq 0 ]; then
		git -c safe.directory="$(cd "$_g" && pwd -P)" -C "$_g" "$@"
	else
		git -C "$_g" "$@"
	fi
}

# The commit and branch uname -v names, as in
# "FreeBSD 15.1-RELEASE-p8 releng/15.1-n283714-3eb35a58c777 GENERIC", or,
# for a snapshot or a kernel built from source, "FreeBSD 16.0-CURRENT #0
# main-n293284-9c8d81a3524f: Mon Dec 28 ...": the branch is the word that
# ends in -n<count>-<commit>, wherever it is.
src_kernel_commit() {
	uname -v | sed -n 's/.*-n[0-9]*-\([0-9a-f]\{12\}\).*/\1/p'
}
src_kernel_branch() {
	uname -v | sed -n 's/^\(.* \)\{0,1\}\([^ ]*\)-n[0-9]*-[0-9a-f]\{12\}.*/\2/p'
}

# The running kernel's version string as it is in the kernel file: the
# first line of kern.version, not uname -v.  A kernel built with "#0 ...:
# <date>" has a newline and a tab in the string, which uname -v shows as
# spaces, so the whole of it never matches the file (K505, K513).  On a
# release, whose string is one line, the two are the same.
src_kernel_version() {
	sysctl -n kern.version | head -1
}

# src_boot_running file: true if file holds the running kernel's version
# string.
src_boot_running() {
	_kv=$(src_kernel_version)
	[ -n "$_kv" ] && grep -qaF -- "$_kv" "$1" 2> /dev/null
}

# The package that installed the running kernel: sets KPKG (its name),
# KPKG_VER and KPKG_REPO, or returns 1 with the reason in SRC_WHY.
src_kernel_pkg() {
	KPKG= KPKG_VER= KPKG_REPO=
	if ! pkg -N > /dev/null 2>&1; then
		SRC_WHY="pkg(8) is not set up here"
		return 1
	fi
	_kp=$(pkg which -q /boot/kernel/kernel 2> /dev/null) || _kp=
	if [ -z "$_kp" ]; then
		SRC_WHY="the kernel was not installed by a package (no pkgbase)"
		return 1
	fi
	_boot=$(sysctl -n kern.bootfile)
	# The running kernel's version string, with its commit, is in the
	# file it was loaded from unless that file was replaced since.
	if ! src_boot_running "$_boot"; then
		why "$_boot is no longer the kernel that is running" \
		    "(restart into it first)"
		return 1
	fi
	_want=$(pkg query '%Fp %Fs' "$_kp" |
	    awk '$1 == "/boot/kernel/kernel" { print $2 }')
	# Only pkg's "1$" form, the hex SHA-256, is checked here and by
	# get-source.sh's unpack.  pkg 2.10 records other forms, such as
	# "2$" and base32 (K506); the package route is then not used.
	case $_want in
	''|'1$'*) ;;
	*)	why "package $_kp records its files' checksums in a form" \
		    "this script cannot check yet (${_want%%\$*}\$...)"
		return 1 ;;
	esac
	if [ "$_want" != "1\$$(sha256 -q "$_boot")" ]; then
		why "the running kernel, $_boot, is not the one" \
		    "package $_kp installed"
		return 1
	fi
	KPKG=$(pkg query %n "$_kp")
	KPKG_VER=$(pkg query %v "$_kp")
	KPKG_REPO=$(pkg query '%At %Av' "$_kp" |
	    awk '$1 == "repository" { print $2 }')
}

# The installed /usr/share/mk, unchanged since its package installed it.
src_check_mk() {
	_mp=$(pkg which -q /usr/share/mk/bsd.kmod.mk 2> /dev/null) || _mp=
	if [ -z "$_mp" ]; then
		SRC_WHY="/usr/share/mk was not installed by a package"
		return 1
	fi
	if ! pkg check -s -q "$_mp" > /dev/null 2>&1; then
		SRC_WHY="/usr/share/mk has files changed since $_mp installed it"
		return 1
	fi
	SRC_MK=/usr/share/mk
}

src_check_git() {
	_d=$1
	command -v git > /dev/null 2>&1 || { SRC_WHY="git is not installed"; return 1; }
	_top=$(src_git "$_d" rev-parse --show-toplevel 2> /dev/null) || _top=
	if [ -z "$_top" ] || [ "$(cd "$_top" && pwd -P)" != "$(cd "$_d" && pwd -P)" ]; then
		SRC_WHY="not a git checkout"
		return 1
	fi
	_kern=$(src_kernel_commit)
	_head=$(src_git "$_d" rev-parse HEAD 2> /dev/null) || _head=none
	case "$_head" in
	"$_kern"*) ;;
	*)	why "a git checkout at $(echo "$_head" | cut -c1-12), but" \
		    "the running kernel was built from $_kern"
		return 1 ;;
	esac
	if [ -n "$(src_git "$_d" status --porcelain)" ]; then
		why "a git checkout at the right commit, but with changes" \
		    "(git status)"
		return 1
	fi
	if [ ! -f "$_d/share/mk/bsd.kmod.mk" ]; then
		SRC_WHY="a git checkout at the right commit, without share/mk"
		return 1
	fi
	SRC_KIND=git
	SRC_MK=$_d/share/mk
	SRC_DESC="git checkout at $_kern"
}

src_check_pkg() {
	_d=$1
	if [ "$(cd "$_d" && pwd -P)" != /usr/src ]; then
		SRC_WHY="not /usr/src, so not checked by pkg"
		return 1
	fi
	src_kernel_pkg || return 1
	_v=$(pkg query %v FreeBSD-src-sys 2> /dev/null) || _v=
	if [ -z "$_v" ]; then
		SRC_WHY="FreeBSD-src-sys is not installed"
		return 1
	fi
	if [ "$_v" != "$KPKG_VER" ]; then
		SRC_WHY="FreeBSD-src-sys is $_v, the kernel package $KPKG_VER"
		return 1
	fi
	if ! pkg check -s -q FreeBSD-src-sys > /dev/null 2>&1; then
		why "FreeBSD-src-sys $_v, but with files changed since" \
		    "it was installed (pkg check -s FreeBSD-src-sys)"
		return 1
	fi
	src_check_mk || return 1
	SRC_KIND=pkg
	SRC_DESC="/usr/src from FreeBSD-src-sys $_v"
}

# The release of a package version: 15.1 of 15.1p8.
src_release() {
	echo "${1%%p[0-9]*}"
}

# src_sums_ok dir sums links: every file in "sums" ("sha256  path") and
# every link in "links" ("sha256 path", the sum of the link's target, as
# pkg takes it) is as recorded, under dir.
src_sums_ok() {
	(cd "$1" && sha256sum -c --quiet "$2" > /dev/null 2>&1) || return 1
	_bad=$(cd "$1" && while read -r _sum _path; do
		[ -L "$_path" ] &&
		    [ "$(printf %s "$(readlink "$_path")" | sha256 -q)" = "$_sum" ] ||
		    echo "$_path"
	done < "$3")
	[ -z "$_bad" ]
}

# A tree made by get-source.sh from a package: .get-source names the
# package's version, .sums and .links hold its files' sums.
src_check_pkgtree() {
	_d=$1
	if [ ! -f "$_d/.get-source" ] || ! grep -qx 'sys=pkg' "$_d/.get-source"; then
		SRC_WHY="not a tree made from a package by get-source.sh"
		return 1
	fi
	_v=$(sed -n 's/^sys_version=//p' "$_d/.get-source")
	src_kernel_pkg || return 1
	if [ "$_v" != "$KPKG_VER" ]; then
		why "made from FreeBSD-src-sys $_v, but the kernel package" \
		    "is $KPKG_VER"
		return 1
	fi
	if ! src_sums_ok "$_d" .sums .links; then
		why "made from FreeBSD-src-sys $_v, but with files or links" \
		    "changed or missing since"
		return 1
	fi
	src_check_mk || return 1
	SRC_KIND=pkgtree
	SRC_DESC="FreeBSD-src-sys $_v, unpacked by get-source.sh"
}

# src_check dir: the first check that passes, or all the reasons.
src_check() {
	SRC_KIND= SRC_DESC= SRC_MK= SRC_WHY=
	if [ ! -f "$1/sys/conf/kmod.mk" ]; then
		SRC_WHY="no FreeBSD kernel source there"
		return 1
	fi
	_why=
	src_check_git "$1" && return 0
	_why=$SRC_WHY
	if [ -f "$1/.get-source" ]; then
		src_check_pkgtree "$1" && return 0
	else
		src_check_pkg "$1" && return 0
	fi
	SRC_WHY="$_why; $SRC_WHY"
	return 1
}

# src_check_progmk dir: dir is a share/mk the programs can be built with.
# Sets PMK_DESC, or returns 1 with the reasons in SRC_WHY.
src_check_progmk() {
	PMK_DESC=
	_m=$1
	if [ ! -f "$_m/src.opts.mk" ]; then
		SRC_WHY="not a source tree's share/mk"
		return 1
	fi
	_m=$(cd "$_m" && pwd -P)
	_up=$(cd "$_m/../.." && pwd -P)
	if [ -f "$_up/.get-source" ] && grep -qx 'mk=pkg' "$_up/.get-source"; then
		_v=$(sed -n 's/^mk_version=//p' "$_up/.get-source")
		src_kernel_pkg || return 1
		if [ "$(src_release "$_v")" != "$(src_release "$KPKG_VER")" ]; then
			SRC_WHY="share/mk from FreeBSD-src $_v, the kernel package $KPKG_VER"
			return 1
		fi
		if ! src_sums_ok "$_up" .mk-sums .mk-links; then
			why "share/mk from FreeBSD-src $_v, but with files changed" \
			    "or missing since"
			return 1
		fi
		PMK_DESC="share/mk from FreeBSD-src $_v, unpacked by get-source.sh"
		return 0
	fi
	_pwhy=
	if [ "$_m" = /usr/src/share/mk ]; then
		src_check_usrsrc_mk && return 0
		_pwhy="$SRC_WHY; "
	fi
	_sd=${SRC_DESC:-} _sk=${SRC_KIND:-} _sm=${SRC_MK:-}
	if src_check_git "$_up"; then
		PMK_DESC="share/mk of the $SRC_DESC"
		_r=0
	else
		SRC_WHY="$_pwhy$SRC_WHY"
		_r=1
	fi
	SRC_DESC=$_sd SRC_KIND=$_sk SRC_MK=$_sm
	return $_r
}

# /usr/src/share/mk from the package FreeBSD-src, unchanged.
src_check_usrsrc_mk() {
	src_kernel_pkg || return 1
	_v=$(pkg query %v FreeBSD-src 2> /dev/null) || _v=
	if [ -z "$_v" ]; then
		SRC_WHY="FreeBSD-src, which has /usr/src/share/mk, is not installed"
		return 1
	fi
	if [ "$(src_release "$_v")" != "$(src_release "$KPKG_VER")" ]; then
		SRC_WHY="FreeBSD-src is $_v, the kernel package $KPKG_VER"
		return 1
	fi
	if ! pkg check -s -q FreeBSD-src > /dev/null 2>&1; then
		why "FreeBSD-src $_v, but with files changed since it was" \
		    "installed (pkg check -s FreeBSD-src)"
		return 1
	fi
	PMK_DESC="/usr/src/share/mk from FreeBSD-src $_v"
}

# src_chosen record [progs]: what get-source.sh chose, with the programs'
# share/mk checked too if "progs" is given.  Sets BASE (unless set),
# MK (for the modules), PMK (for the programs), SRC_DESC, PMK_DESC and
# SRC_WARN (a warning to show, for a choice made with -F); returns 1 with
# the reason in SRC_WHY if a check fails.
src_chosen() {
	SRC_WARN=
	_force=0
	PMK=
	if [ -f "$1" ]; then
		_force=$(sed -n 's/^force=//p' "$1")
		PMK=$(sed -n 's/^mk=//p' "$1")
		[ -n "${BASE:-}" ] || BASE=$(sed -n 's/^dir=//p' "$1")
	fi
	if [ -z "${BASE:-}" ]; then
		SRC_WHY="no source chosen: run tools/get-source.sh"
		return 1
	fi
	if src_check "$BASE"; then
		MK=$SRC_MK
	elif [ "$_force" = 1 ]; then
		SRC_WARN="$BASE fails the checks, used because of get-source.sh -F: $SRC_WHY"
		SRC_DESC="unchecked, chosen with -F"
		MK=$BASE/share/mk
		[ -f "$MK/bsd.kmod.mk" ] || MK=/usr/share/mk
	else
		SRC_WHY="$BASE: $SRC_WHY"
		return 1
	fi
	[ "${2:-}" = progs ] || return 0
	if [ -z "$PMK" ]; then
		SRC_WHY="no share/mk chosen for the programs: run tools/get-source.sh"
		return 1
	fi
	if ! src_check_progmk "$PMK"; then
		if [ "$_force" != 1 ]; then
			SRC_WHY="$PMK: $SRC_WHY"
			return 1
		fi
		SRC_WARN="${SRC_WARN:+$SRC_WARN; }$PMK fails the checks, used because of get-source.sh -F: $SRC_WHY"
		PMK_DESC="unchecked, chosen with -F"
	fi
}
