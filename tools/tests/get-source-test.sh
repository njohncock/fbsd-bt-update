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
# Tests for tools/get-source.sh and tools/source.sh, as an ordinary user,
# with no network: the git route fetches from a local repository made
# from FREEBSD, a clone of FreeBSD's source holding the running kernel's
# commit (default ../freebsd-src beside this repository).  The package
# route runs only when PKGFILE names the FreeBSD-src-sys package of the
# running kernel, already on disk.  obj/source is kept and put back.
#
# usage: [PKGFILE=file] tools/tests/get-source-test.sh
#

set -u

REPO=$(cd "$(dirname "$0")/../.." && pwd)
GS=$REPO/tools/get-source.sh
FREEBSD=${FREEBSD:-$(cd "$REPO/.." && pwd)/freebsd-src}
T=$(mktemp -d)
pass=0 fail=0

[ -f "$REPO/obj/source" ] && cp "$REPO/obj/source" "$T/source.keep"
cleanup() {
	if [ -f "$T/source.keep" ]; then
		cp "$T/source.keep" "$REPO/obj/source"
	else
		rm -f "$REPO/obj/source"
	fi
	chmod -R u+w "$T" 2> /dev/null
	rm -rf "$T"
}
trap cleanup EXIT

. "$REPO/tools/source.sh"
kern=$(src_kernel_commit)
full=$(git -C "$FREEBSD" rev-parse "$kern^{commit}") ||
    { echo "no commit $kern in $FREEBSD (set FREEBSD)"; exit 1; }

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

recorded() {
	sed -n 's/^dir=//p' "$REPO/obj/source"
}

# A small git tree at the kernel's commit: only what src_check reads.
mktree() {
	git clone -q --shared --no-checkout "$FREEBSD" "$1" &&
	git -C "$1" sparse-checkout set sys/conf share/mk &&
	git -C "$1" -c advice.detachedHead=false checkout -q "$full"
}

echo "== git trees"
mktree "$T/good" || exit 1
expect "right commit, clean: used" 0 "using $T/good: git checkout at $kern" \
    "$GS" -s "$T/good"
[ "$(recorded)" = "$(cd "$T/good" && pwd -P)" ] && ok "recorded" || no "recorded"
expect "used again, the same" 0 "using $T/good" "$GS" -s "$T/good"

mktree "$T/old" && git -C "$T/old" -c advice.detachedHead=false checkout -q "$full~1"
expect "wrong commit: refused" 1 "but the running kernel was built from $kern" \
    "$GS" -s "$T/old"

mktree "$T/changed" && echo "# changed" >> "$T/changed/sys/conf/kmod.mk"
expect "a file changed: refused" 1 "with changes" "$GS" -s "$T/changed"

mktree "$T/added" && : > "$T/added/sys/conf/extra"
expect "a file added: refused" 1 "with changes" "$GS" -s "$T/added"

mktree "$T/nomk" && git -C "$T/nomk" sparse-checkout set sys/conf
expect "no share/mk: refused" 1 "without share/mk" "$GS" -s "$T/nomk"

echo "== trees no check can test"
mkdir -p "$T/plain/sys" "$T/plain/share"
cp -R "$T/good/sys/conf" "$T/plain/sys/"
cp -R "$T/good/share/mk" "$T/plain/share/"
expect "plain copy: refused" 1 "not a git checkout; not /usr/src" \
    "$GS" -s "$T/plain"
expect "plain copy with -F: used, warned" 0 "WARNING: .*may crash" \
    "$GS" -s "$T/plain" -F
grep -qx 'force=1' "$REPO/obj/source" && ok "-F recorded" || no "-F recorded"
expect "-F without -s: usage" 2 "usage" "$GS" -F
expect "not a source tree: refused" 1 "no FreeBSD kernel source" "$GS" -s "$T"
expect "/usr/src refused here (K403)" 1 "not using /usr/src" \
    sh -c "DEST=$T/none ROUTE=git '$GS' -n; exit 1"

echo "== DEST"
mkdir "$T/theirs"
expect "DEST not made by the script: left alone" 1 "left alone" \
    env DEST="$T/theirs" "$GS" -n
[ -d "$T/theirs" ] && ok "DEST still there" || no "DEST still there"

echo "== git route, from a local repository"
git init -q --bare "$T/remote.git"
echo "$(cd "$FREEBSD" && git rev-parse --git-common-dir | sed "s|^\([^/]\)|$FREEBSD/\1|")/objects" \
    > "$T/remote.git/objects/info/alternates"
git -C "$T/remote.git" config uploadpack.allowFilter true
git -C "$T/remote.git" config uploadpack.allowAnySHA1InWant true
branch=$(src_kernel_branch)
git -C "$T/remote.git" update-ref "refs/heads/$branch" "$full"
expect "-n says the git download" 0 "download:  about 160 MiB" \
    env DEST="$T/g" ROUTE=git GIT_URL="file://$T/remote.git" "$GS" -n
[ ! -e "$T/g" ] && ok "-n made nothing" || no "-n made nothing"
expect "not on a terminal, no -y: refused" 1 "add -y" \
    env DEST="$T/g" ROUTE=git GIT_URL="file://$T/remote.git" "$GS"
expect "fetched, at the branch head" 0 "using $T/g: git checkout at $kern" \
    env DEST="$T/g" ROUTE=git GIT_URL="file://$T/remote.git" "$GS" -y
[ -d "$T/g/sys/netgraph/bluetooth" ] && [ -f "$T/g/share/mk/bsd.kmod.mk" ] &&
    [ ! -e "$T/g/lib" ] && ok "only sys and share/mk" || no "only sys and share/mk"
expect "second run: found, nothing fetched" 0 "using $T/g: git" \
    env DEST="$T/g" ROUTE=git GIT_URL="file://$T/remote.git" "$GS" -y
# The branch moved on: the commit is found among its recent ones.
tree=$(git -C "$T/remote.git" rev-parse "$full^{tree}")
next=$(echo "later" | git -C "$T/remote.git" commit-tree "$tree" -p "$full")
git -C "$T/remote.git" update-ref "refs/heads/$branch" "$next"
expect "fetched, behind the branch head" 0 "using $T/g2: git checkout at $kern" \
    env DEST="$T/g2" ROUTE=git GIT_URL="file://$T/remote.git" "$GS" -y
# A tree it made, no longer right: replaced after asking.
git -C "$T/g2" -c user.name=test -c user.email=test@invalid \
    commit -q --allow-empty -m later
expect "its own stale tree: replaced" 0 "replaces: +$T/g2, made by this script" \
    env DEST="$T/g2" ROUTE=git GIT_URL="file://$T/remote.git" "$GS" -y
expect "and then right" 0 "using $T/g2: git checkout at $kern" "$GS" -s "$T/g2"

if [ -n "${PKGFILE:-}" ]; then
	echo "== package route, from PKGFILE"
	expect "-n says the package download" 0 "download:  [0-9]+ MiB" \
	    env -u PKGFILE DEST="$T/p" ROUTE=pkg "$GS" -n
	expect "unpacked and checked" 0 "using $T/p: FreeBSD-src-sys" \
	    env DEST="$T/p" ROUTE=pkg PKGFILE="$PKGFILE" "$GS" -y
	expect "second run: found" 0 "using $T/p: FreeBSD-src-sys" \
	    env DEST="$T/p" "$GS" -n
	f=sys/conf/files
	cp "$T/p/$f" "$T/f.keep"
	echo "# changed" >> "$T/p/$f"
	expect "a file changed: refused" 1 "files changed or missing" "$GS" -s "$T/p"
	rm "$T/p/$f"
	expect "a file missing: refused" 1 "files changed or missing" "$GS" -s "$T/p"
	cp "$T/f.keep" "$T/p/$f"
	expect "put back: used" 0 "using $T/p" "$GS" -s "$T/p"
	l=$(awk 'NR == 1 { print $2 }' "$T/p/.links")
	if [ -n "$l" ]; then
		t=$(readlink "$T/p/$l")
		ln -sf "elsewhere" "$T/p/$l"
		expect "a link changed: refused" 1 "links changed" "$GS" -s "$T/p"
		ln -sf "$t" "$T/p/$l"
	fi
	sed -i '' 's/^version=.*/version=0.0/' "$T/p/.get-source"
	expect "another version: refused" 1 "but the kernel package" "$GS" -s "$T/p"
	expect "another version, its own: replaced" 0 "replaces: +$T/p, made by this script" \
	    env DEST="$T/p" ROUTE=pkg PKGFILE="$PKGFILE" "$GS" -y
	expect "and then right" 0 "using $T/p: FreeBSD-src-sys" "$GS" -s "$T/p"
else
	echo "== package route skipped: set PKGFILE"
fi

echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
