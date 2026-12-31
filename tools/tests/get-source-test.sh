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
# routes run only when PKGFILE names the FreeBSD-src-sys package of the
# running kernel, already on disk, and MKPKGFILE the FreeBSD-src package
# of its release (by default one in /var/cache/pkg, which is only read).
# obj/source is kept and put back.
#
# usage: [PKGFILE=file] [MKPKGFILE=file] tools/tests/get-source-test.sh
#

set -u

REPO=$(cd "$(dirname "$0")/../.." && pwd)
. "$REPO/tools/tests/lib.sh"
GS=$REPO/tools/get-source.sh
FREEBSD=${FREEBSD:-$(cd "$REPO/.." && pwd)/freebsd-src}
T=$(mktemp -d)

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

# The branch and commit read from each form of uname -v, and the running
# kernel's version found in a kernel file whose version string has a
# newline, with uname and sysctl faked (K505).
REL='FreeBSD 15.1-RELEASE-p8 releng/15.1-n283714-3eb35a58c777 GENERIC'
SNAP='FreeBSD 16.0-CURRENT #0 main-n293284-9c8d81a3524f: Mon Dec 28 11:49:37 UTC 2026     root@releng3.nyi.freebsd.org:/usr/obj/usr/src/amd64.amd64/sys/GENERIC'
parse() {
	sh -c "uname() { echo '$1'; }; . '$REPO/tools/source.sh';
	    echo \"\$(src_kernel_branch) \$(src_kernel_commit)\""
}
expect "release: branch and commit" 0 "^releng/15.1 3eb35a58c777\$" parse "$REL"
expect "snapshot (#0): branch and commit" 0 "^main 9c8d81a3524f\$" parse "$SNAP"
printf 'junk\0FreeBSD 16.0-CURRENT #0 main-n293284-9c8d81a3524f: Mon Dec 28 11:49:37 UTC 2026\n    root@releng3.nyi.freebsd.org:/usr/obj/usr/src/amd64.amd64/sys/GENERIC\n\0junk' > "$T/kernel"
running() {
	sh -c "sysctl() { printf '%s\n' '$1' '    root@releng3:/usr/obj'; };
	    . '$REPO/tools/source.sh'; src_boot_running '$T/kernel' && echo yes || echo no"
}
expect "kernel file with a newline: running" 0 "^yes\$" \
    running 'FreeBSD 16.0-CURRENT #0 main-n293284-9c8d81a3524f: Mon Dec 28 11:49:37 UTC 2026'
expect "another kernel file: not running" 0 "^no\$" \
    running 'FreeBSD 16.0-CURRENT #0 main-n293300-0123456789ab: Tue Dec 29 11:49:37 UTC 2026'
expect "src_kernel_version: the first line of kern.version" 0 \
    "^FreeBSD 16.0-CURRENT #0 main-n293284-9c8d81a3524f: Mon Dec 28 11:49:37 UTC 2026\$" \
    sh -c "sysctl() { printf '%s\n' 'FreeBSD 16.0-CURRENT #0 main-n293284-9c8d81a3524f: Mon Dec 28 11:49:37 UTC 2026' '    root@releng3:/usr/obj'; };
    . '$REPO/tools/source.sh'; src_kernel_version"

# The package route only with pkg's "1$" checksums, with pkg and sysctl
# faked (K506).  The fakes live in a file, sourced before source.sh.
cat > "$T/fakepkg.sh" <<'EOF'
sysctl() {
	case $2 in
	kern.bootfile) echo "$KFILE" ;;
	kern.version) echo 'FreeBSD 16.0-CURRENT #0 main-n293284-9c8d81a3524f: Mon Dec 28 11:49:37 UTC 2026' ;;
	esac
}
pkg() {
	case $1 in
	-N) ;;
	which) echo FreeBSD-kernel-generic-16 ;;
	query)
		case $2 in
		'%Fp %Fs') echo "/boot/kernel/kernel $KSUM" ;;
		%n) echo FreeBSD-kernel-generic ;;
		%v) echo 16 ;;
		*) echo 'repository base' ;;
		esac ;;
	esac
}
EOF
kpkg() {
	KFILE="$T/kernel" KSUM="$1" sh -c '. "$1"; . "$2"
	    if src_kernel_pkg; then echo "ok $KPKG $KPKG_REPO"
	    else echo "$SRC_WHY"; exit 1; fi' kpkg "$T/fakepkg.sh" "$REPO/tools/source.sh"
}
ksum=$(sha256 -q "$T/kernel")
expect 'pkg 1$, the right sum: package route' 0 '^ok FreeBSD-kernel-generic base$' \
    kpkg "1\$$ksum"
expect 'pkg 1$, another sum: refused' 1 'is not the one package' \
    kpkg '1$0000000000000000000000000000000000000000000000000000000000000000'
expect 'pkg 2$ (pkg 2.10): refused, saying why' 1 'cannot check yet [(]2[$][.][.][.][)]' \
    kpkg '2$knb4hw4tciusm69f7hy8hgx75ytsj6xsd6hxnoxh7zzecd5f7wpjhhaogoxhn1i4imxtwamu6ctpa43un4g4xg6opoah4k4bidiianb'

. "$REPO/tools/source.sh"
kern=$(src_kernel_commit)
full=$(git -C "$FREEBSD" rev-parse "$kern^{commit}") ||
    { echo "no commit $kern in $FREEBSD (set FREEBSD)"; exit 1; }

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
expect "right commit, clean: used" 0 "kernel source: $T/good, git checkout at $kern" \
    "$GS" -s "$T/good"
[ "$(recorded)" = "$(cd "$T/good" && pwd -P)" ] && ok "recorded" || no "recorded"
expect "used again, the same" 0 "kernel source: $T/good" "$GS" -s "$T/good"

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
expect "-n says the git download" 0 "download: +about 160 MiB" \
    env DEST="$T/g" ROUTE=git GIT_URL="file://$T/remote.git" "$GS" -n
[ ! -e "$T/g" ] && ok "-n made nothing" || no "-n made nothing"
expect "not on a terminal, no -y: refused" 1 "add -y" \
    env DEST="$T/g" ROUTE=git GIT_URL="file://$T/remote.git" "$GS"
expect "fetched, at the branch head" 0 "kernel source: $T/g, git checkout at $kern" \
    env DEST="$T/g" ROUTE=git GIT_URL="file://$T/remote.git" "$GS" -y
[ -d "$T/g/sys/netgraph/bluetooth" ] && [ -f "$T/g/share/mk/bsd.kmod.mk" ] &&
    [ ! -e "$T/g/lib" ] && ok "only sys and share/mk" || no "only sys and share/mk"
expect "second run: found, nothing fetched" 0 "kernel source: $T/g, git" \
    env DEST="$T/g" ROUTE=git GIT_URL="file://$T/remote.git" "$GS" -y
# The branch moved on: the commit is found among its recent ones.
tree=$(git -C "$T/remote.git" rev-parse "$full^{tree}")
next=$(echo "later" | git -C "$T/remote.git" commit-tree "$tree" -p "$full")
git -C "$T/remote.git" update-ref "refs/heads/$branch" "$next"
expect "fetched, behind the branch head" 0 "kernel source: $T/g2, git checkout at $kern" \
    env DEST="$T/g2" ROUTE=git GIT_URL="file://$T/remote.git" "$GS" -y
# A tree it made, no longer right: replaced after asking.
git -C "$T/g2" -c user.name=test -c user.email=test@invalid \
    commit -q --allow-empty -m later
expect "its own stale tree: replaced" 0 "replaces: +$T/g2, made by this script" \
    env DEST="$T/g2" ROUTE=git GIT_URL="file://$T/remote.git" "$GS" -y
expect "and then right" 0 "kernel source: $T/g2, git checkout at $kern" "$GS" -s "$T/g2"

if [ -n "${PKGFILE:-}" ]; then
	echo "== package route, from PKGFILE"
	expect "-n says the package download" 0 "download: +[0-9]+ MiB" \
	    env -u PKGFILE DEST="$T/p" ROUTE=pkg "$GS" -n
	expect "unpacked and checked" 0 "kernel source: $T/p, FreeBSD-src-sys" \
	    env DEST="$T/p" ROUTE=pkg PKGFILE="$PKGFILE" "$GS" -y
	expect "second run: found" 0 "kernel source: $T/p, FreeBSD-src-sys" \
	    env DEST="$T/p" "$GS" -n
	f=sys/conf/files
	cp "$T/p/$f" "$T/f.keep"
	echo "# changed" >> "$T/p/$f"
	expect "a file changed: refused" 1 "changed or missing" "$GS" -s "$T/p"
	rm "$T/p/$f"
	expect "a file missing: refused" 1 "changed or missing" "$GS" -s "$T/p"
	cp "$T/f.keep" "$T/p/$f"
	expect "put back: used" 0 "kernel source: $T/p" "$GS" -s "$T/p"
	l=$(awk 'NR == 1 { print $2 }' "$T/p/.links")
	if [ -n "$l" ]; then
		t=$(readlink "$T/p/$l")
		ln -sf "elsewhere" "$T/p/$l"
		expect "a link changed: refused" 1 "changed or missing" "$GS" -s "$T/p"
		ln -sf "$t" "$T/p/$l"
	fi
	sed -i '' 's/^sys_version=.*/sys_version=0.0/' "$T/p/.get-source"
	expect "another version: refused" 1 "but the kernel package" "$GS" -s "$T/p"
	expect "another version, its own: replaced" 0 "replaces: +$T/p, made by this script" \
	    env DEST="$T/p" ROUTE=pkg PKGFILE="$PKGFILE" "$GS" -y
	expect "and then right" 0 "kernel source: $T/p, FreeBSD-src-sys" "$GS" -s "$T/p"

	# The fetch step itself, with a stand-in pkg that puts PKGFILE where
	# pkg fetch -o puts a package (DIR/Hashed/name~hash.pkg); every other
	# use of pkg goes to the real one.
	mkdir -p "$T/bin"
	cat > "$T/bin/pkg" <<-STUB
	#!/bin/sh
	case " \$* " in
	*" fetch "*" -y "*)
		while [ \$# -gt 0 ]; do
			[ "\$1" = -o ] && o=\$2
			shift
		done
		mkdir -p "\$o/Hashed" && cp "$PKGFILE" "\$o/Hashed/" ;;
	*) exec /usr/sbin/pkg "\$@" ;;
	esac
	STUB
	chmod +x "$T/bin/pkg"
	expect "fetched by pkg fetch: found and unpacked" 0 \
	    "kernel source: $T/pf, FreeBSD-src-sys" \
	    env -u PKGFILE PATH="$T/bin:$PATH" DEST="$T/pf" ROUTE=pkg "$GS" -y
	rm -rf "$T/pf"

	echo "== share/mk for the programs"
	expect "/usr/src/share/mk from FreeBSD-src accepted here" 0 \
	    "FreeBSD-src $(src_release "$(pkg query %v FreeBSD-src)")" \
	    sh -c ". '$REPO/tools/source.sh'; src_check_progmk /usr/src/share/mk && echo \"\$PMK_DESC\""
	expect "-n: kernel source by package, share/mk by git" 0 \
	    "share/mk: +share/mk at commit $kern.*" \
	    env USRSRC=/nonexistent DEST="$T/pm" ROUTE=pkg PKGFILE="$PKGFILE" \
	    GIT_URL="file://$T/remote.git" "$GS" -n
	expect "-n: share/mk by git is about 16 MiB" 0 "download: +about 16 MiB" \
	    env USRSRC=/nonexistent DEST="$T/pm" ROUTE=pkg PKGFILE="$PKGFILE" \
	    GIT_URL="file://$T/remote.git" "$GS" -n
	expect "fetched: package, and share/mk by git" 0 \
	    "share/mk: share/mk of the git checkout at $kern" \
	    env USRSRC=/nonexistent DEST="$T/pm" ROUTE=pkg PKGFILE="$PKGFILE" \
	    GIT_URL="file://$T/remote.git" "$GS" -y
	grep -qx "mk=$(cd "$T/pm" && pwd -P)/.mk/share/mk" "$REPO/obj/source" &&
	    ok "recorded: share/mk in .mk" || no "recorded: share/mk in .mk"
	expect "second run: both found" 0 "share/mk: share/mk of the git" \
	    env USRSRC=/nonexistent DEST="$T/pm" "$GS" -n
	expect_not "second run: nothing to download" "download:" \
	    env USRSRC=/nonexistent DEST="$T/pm" "$GS" -n
	expect "-n without git: FreeBSD-src, with the git hint" 0 \
	    "with git installed, share/mk would be about 16 MiB" \
	    env USRSRC=/nonexistent DEST="$T/pk" ROUTE=pkg MKROUTE=pkg \
	    PKGFILE="$PKGFILE" "$GS" -n
	MKPKGFILE=${MKPKGFILE:-$(ls /var/cache/pkg/FreeBSD-src-"$(pkg query %v FreeBSD-src)"~*.pkg 2> /dev/null | head -1)}
	if [ -n "$MKPKGFILE" ]; then
		expect "fetched: both from packages" 0 \
		    "share/mk: share/mk from FreeBSD-src .*unpacked by get-source.sh" \
		    env USRSRC=/nonexistent DEST="$T/pk" ROUTE=pkg MKROUTE=pkg \
		    PKGFILE="$PKGFILE" MKPKGFILE="$MKPKGFILE" "$GS" -y
		[ -f "$T/pk/share/mk/src.opts.mk" ] && [ ! -e "$T/pk/lib" ] &&
		    [ ! -e "$T/pk/.fetch" ] && ok "only share/mk kept" ||
		    no "only share/mk kept"
		echo "# changed" >> "$T/pk/share/mk/src.opts.mk"
		expect "share/mk changed: refused" 1 "changed or missing" \
		    sh -c ". '$REPO/tools/source.sh'; src_check_progmk '$T/pk/share/mk' || { echo \"\$SRC_WHY\"; exit 1; }"
		expect "and refused by build.sh's check" 1 "changed or missing" \
		    sh -c ". '$REPO/tools/source.sh'; src_chosen '$REPO/obj/source' progs || { echo \"\$SRC_WHY\"; exit 1; }"
		expect "but not by the modules' check" 0 "^ok" \
		    sh -c ". '$REPO/tools/source.sh'; src_chosen '$REPO/obj/source' && echo ok"
		# The kernel source stale, share/mk replaced too: both are
		# fetched; then only the kernel source stale: share/mk kept.
		expect "share/mk stale, its own: replaced" 0 "replaces:" \
		    env USRSRC=/nonexistent DEST="$T/pk" ROUTE=pkg MKROUTE=pkg \
		    PKGFILE="$PKGFILE" MKPKGFILE="$MKPKGFILE" "$GS" -y
		sed -i '' 's/^sys_version=.*/sys_version=0.0/' "$T/pk/.get-source"
		expect_not "kernel source stale: share/mk not fetched again" \
		    "share/mk: +from the package" \
		    env USRSRC=/nonexistent DEST="$T/pk" ROUTE=pkg MKROUTE=pkg \
		    PKGFILE="$PKGFILE" MKPKGFILE="$MKPKGFILE" "$GS" -n
		expect "kernel source stale: replaced, share/mk kept" 0 \
		    "share/mk: share/mk from FreeBSD-src" \
		    env USRSRC=/nonexistent DEST="$T/pk" ROUTE=pkg MKROUTE=pkg \
		    PKGFILE="$PKGFILE" MKPKGFILE="$MKPKGFILE" "$GS" -y
		expect "and both right" 0 "share/mk: share/mk from FreeBSD-src" \
		    env USRSRC=/nonexistent DEST="$T/pk" "$GS" -n
	else
		echo "== FreeBSD-src package route skipped: set MKPKGFILE"
	fi
else
	echo "== package routes skipped: set PKGFILE"
fi

summary
