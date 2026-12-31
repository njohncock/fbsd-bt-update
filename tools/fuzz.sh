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
# Build and run the libFuzzer targets in
# freebsd/usr.sbin/bluetooth/bluetoothd/tests/fuzz (task H2a, D507), as
# an ordinary user.  Everything goes under obj/fuzz; nothing is
# installed, and no radio or root is used.
#
# usage: tools/fuzz.sh [-n] build
#        tools/fuzz.sh [-n] run TARGET SECONDS
#        tools/fuzz.sh [-n] seeds TARGET
#
#   build	Compile each target with base clang under libFuzzer, ASan
#		and UBSan, with the warnings of WARNS=6 as errors, and make
#		the starting inputs (mkseeds).
#   run		Run TARGET for SECONDS; its corpus grows in
#		obj/fuzz/corpus/TARGET, and a crash is kept in
#		obj/fuzz/crashes/TARGET.
#   seeds	Run TARGET once over its starting inputs only.
#   -n		Only print the commands.
#
# A target's starting inputs are in obj/fuzz/seeds/TARGET.
#

set -eu

REPO=$(cd "$(dirname "$0")/.." && pwd)
SRC=$REPO/freebsd/usr.sbin/bluetooth/bluetoothd
FUZZ=$SRC/tests/fuzz
OUT=$REPO/obj/fuzz
CC=${CC:-cc}
TARGETS="fuzz_sdp_answer fuzz_sdp_saved"
USAGE="usage: $0 [-n] build | run TARGET SECONDS | seeds TARGET"

# The warnings bsd.sys.mk gives for WARNS=6, as the normal build uses.
WARN="-W -Wall -Werror -Wcast-align -Wcast-qual -Wchar-subscripts
    -Wmissing-prototypes -Wmissing-variable-declarations -Wnested-externs
    -Wold-style-definition -Wpointer-arith -Wreturn-type -Wshadow
    -Wstrict-prototypes -Wswitch -Wunused-parameter -Wwrite-strings
    -Wno-pointer-sign -Wno-empty-body -Wno-format-zero-length"
SAN="-fsanitize=address,undefined -fno-sanitize-recover=undefined"
COMMON="-g -O1 -std=gnu17 -fno-omit-frame-pointer -DCLOCK_TESTING
    -I$SRC $WARN"

dry=false
while getopts n opt; do
	case $opt in
	n) dry=true ;;
	*) echo "$USAGE" >&2; exit 2 ;;
	esac
done
shift $((OPTIND - 1))

die() {
	echo "$0: $*" >&2
	exit 1
}

run() {
	echo "$*"
	$dry || "$@"
}

# The sdp.c sources each target is built with.
sources() {
	case $1 in
	fuzz_sdp_answer|fuzz_sdp_saved) echo "$SRC/sdp.c $SRC/clock.c" ;;
	*) die "no target $1 (targets: $TARGETS)" ;;
	esac
}

target() {
	case " $TARGETS " in
	*" $1 "*) ;;
	*) die "no target $1 (targets: $TARGETS)" ;;
	esac
	[ -x "$OUT/$1" ] || $dry || die "$1 is not built: $0 build"
}

do_build() {
	run mkdir -p "$OUT"
	for t in $TARGETS; do
		# shellcheck disable=SC2046,SC2086
		run "$CC" $COMMON -fsanitize=fuzzer $SAN -o "$OUT/$t" \
		    "$FUZZ/$t.c" $(sources "$t")
	done
	# shellcheck disable=SC2086
	run "$CC" $COMMON $SAN -o "$OUT/mkseeds" "$FUZZ/mkseeds.c" \
	    "$SRC/sdp.c" "$SRC/clock.c"
	run rm -rf "$OUT/seeds"
	run mkdir -p "$OUT/seeds/fuzz_sdp_answer" "$OUT/seeds/fuzz_sdp_saved"
	run "$OUT/mkseeds" "$OUT/seeds/fuzz_sdp_answer" \
	    "$OUT/seeds/fuzz_sdp_saved"
}

do_run() {
	t=$1 secs=$2
	case $secs in
	''|*[!0-9]*) die "SECONDS must be a number: $secs" ;;
	esac
	target "$t"
	run mkdir -p "$OUT/corpus/$t" "$OUT/crashes/$t"
	run "$OUT/$t" -max_total_time="$secs" -print_final_stats=1 \
	    -artifact_prefix="$OUT/crashes/$t/" \
	    "$OUT/corpus/$t" "$OUT/seeds/$t"
}

do_seeds() {
	target "$1"
	run "$OUT/$1" -runs=0 "$OUT/seeds/$1"
}

[ $# -ge 1 ] || { echo "$USAGE" >&2; exit 2; }
cmd=$1
shift
case $cmd in
build)	[ $# -eq 0 ] || { echo "$USAGE" >&2; exit 2; }; do_build ;;
run)	[ $# -eq 2 ] || { echo "$USAGE" >&2; exit 2; }; do_run "$1" "$2" ;;
seeds)	[ $# -eq 1 ] || { echo "$USAGE" >&2; exit 2; }; do_seeds "$1" ;;
*)	echo "$USAGE" >&2; exit 2 ;;
esac
