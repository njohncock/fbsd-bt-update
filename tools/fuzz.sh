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
# freebsd/usr.sbin/bluetooth/bluetoothd/tests/fuzz (tasks H2a, D507, H2b,
# D521, H2c, D527, H2d, D535, H2e, D546, H2f, D551, H2g, D556, and H2h,
# D563), as an ordinary user.  Everything goes under obj/fuzz;
# nothing is installed, and no radio or root is used.  fuzz_hid_map is
# built with libusbhid's parse.c, data.c and descr.c from USBHID_SRC
# (by default the releng/15.1 clone beside this one) under the same
# sanitizers, so a bad read inside base's parser is seen too; those
# files with their own warnings, not this project's as errors, and
# without UBSan's shift-base check: parse.c:372 shifts a sign-extended
# vendor Usage Page left, undefined in C, on every map with one, the
# K580's and the DualSense's included (K518, D519); every other check
# stays on there, and all of them on this project's own code.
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
USBHID_SRC=${USBHID_SRC:-$REPO/../freebsd-src-15.1/lib/libusbhid}
TARGETS="fuzz_sdp_answer fuzz_sdp_saved fuzz_hid_map fuzz_gatt fuzz_hogp_cache"
TARGETS="$TARGETS fuzz_smp"
TARGETS="$TARGETS fuzz_le_scan fuzz_classic_scan"
TARGETS="$TARGETS fuzz_le_hci fuzz_classic_hci"
TARGETS="$TARGETS fuzz_client"
TARGETS="$TARGETS fuzz_device_file fuzz_store_dir"
TARGETS="$TARGETS fuzz_hcsecd"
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

USBHID_OBJS="$OUT/usbhid/parse.o $OUT/usbhid/data.o $OUT/usbhid/descr.o"

# The sources and objects each target is built with.
sources() {
	case $1 in
	fuzz_sdp_answer|fuzz_sdp_saved) echo "$SRC/sdp.c $SRC/clock.c" ;;
	fuzz_hid_map) echo "$SRC/hid_abilities.c $SRC/hid_release.c" \
	    "$USBHID_OBJS" ;;
	fuzz_gatt|fuzz_hogp_cache) echo "$SRC/hogp.c $SRC/gatt.c" \
	    "$SRC/att.c $SRC/clock.c" ;;
	fuzz_smp) echo "-I$SRC/tests -DOPENSSL_API_COMPAT=0x30000000L" \
	    "$SRC/le_sm.c $SRC/le_crypto.c $SRC/clock.c" \
	    "$SRC/tests/smp_peer.c -lcrypto -lprivateatf-c" ;;
	fuzz_le_scan|fuzz_le_hci) echo "-I$REPO/freebsd/sys -DLE_TESTING -DHCI_TESTING" \
	    "-DOPENSSL_API_COMPAT=0x30000000L $FUZZ/fuzz_adapter.c" \
	    "$SRC/le.c $SRC/le_conn.c $SRC/le_pair.c $SRC/le_hid.c" \
	    "$SRC/le_gatt.c $SRC/hci.c $SRC/priv.c $SRC/le_sm.c" \
	    "$SRC/le_crypto.c $SRC/hogp.c $SRC/gatt.c $SRC/att.c" \
	    "$SRC/ad.c $SRC/clock.c $SRC/evq.c" \
	    "-lbluetooth -lnv -lcrypto -lcasper" ;;
	fuzz_classic_scan|fuzz_classic_hci) echo "-I$REPO/freebsd/sys -DCLASSIC_TESTING" \
	    "-DHCI_TESTING $FUZZ/fuzz_adapter.c $SRC/classic.c" \
	    "$SRC/classic_pair.c $SRC/classic_hid.c $SRC/ad.c $SRC/hci.c" \
	    "$SRC/priv.c" \
	    "$SRC/clock.c $SRC/evq.c $SRC/sdp.c -lbluetooth -lnv -lcasper" ;;
	fuzz_client) echo "-I$REPO/freebsd/sys -I$SRC/tests -DCLIENT_TESTING" \
	    "-DDAEMON_TESTING -DHID_TESTING $FUZZ/fuzz_adapter.c" \
	    "$SRC/tests/fake_le.c $SRC/client.c $SRC/daemon.c" \
	    "$SRC/daemon_adapter.c $SRC/daemon_attach.c" \
	    "$SRC/daemon_devices.c $SRC/daemon_gatt.c $SRC/daemon_pair.c" \
	    "$SRC/hid.c $SRC/hid_release.c $SRC/hid_abilities.c" \
	    "$SRC/device_store.c $SRC/hcsecd_import.c $SRC/priv.c" \
	    "$SRC/sdp.c $SRC/clock.c" \
	    "$SRC/evq.c -lbluetooth -lnv -lcasper -lusbhid" ;;
	fuzz_device_file) echo "$SRC/device_store.c" ;;
	fuzz_hcsecd) echo "$SRC/hcsecd_import.c" ;;
	fuzz_store_dir) echo "$FUZZ/fuzz_adapter.c $SRC/device_store.c" \
	    "-lbluetooth" ;;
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
	[ -f "$USBHID_SRC/parse.c" ] || die "no libusbhid in $USBHID_SRC"
	run mkdir -p "$OUT/usbhid"
	for f in parse data descr; do
		# shellcheck disable=SC2086
		run "$CC" -g -O1 -std=gnu17 -fno-omit-frame-pointer \
		    -fsanitize=fuzzer-no-link $SAN -fno-sanitize=shift-base \
		    -I"$USBHID_SRC" \
		    -c -o "$OUT/usbhid/$f.o" "$USBHID_SRC/$f.c"
	done
	for t in $TARGETS; do
		# shellcheck disable=SC2046,SC2086
		run "$CC" $COMMON -fsanitize=fuzzer $SAN -o "$OUT/$t" \
		    "$FUZZ/$t.c" $(sources "$t")
	done
	# shellcheck disable=SC2086
	run "$CC" $COMMON $SAN -I"$SRC/tests" -o "$OUT/mkseeds" \
	    "$FUZZ/mkseeds.c" "$SRC/sdp.c" "$SRC/clock.c" \
	    "$SRC/hid_release.c" "$SRC/hogp.c" "$SRC/gatt.c" "$SRC/att.c" \
	    "$SRC/tests/simdev.c" "$SRC/tests/simmouse.c" \
	    "$SRC/device_store.c" -lusbhid -lprivateatf-c
	run rm -rf "$OUT/seeds"
	for t in $TARGETS; do
		run mkdir -p "$OUT/seeds/$t"
	done
	run "$OUT/mkseeds" "$OUT/seeds"
}

do_run() {
	t=$1 secs=$2
	case $secs in
	''|*[!0-9]*) die "SECONDS must be a number: $secs" ;;
	esac
	target "$t"
	run mkdir -p "$OUT/corpus/$t" "$OUT/crashes/$t" "$OUT/work"
	run env FUZZ_WORK="$OUT/work/$t" "$OUT/$t" -max_total_time="$secs" -print_final_stats=1 \
	    -artifact_prefix="$OUT/crashes/$t/" \
	    "$OUT/corpus/$t" "$OUT/seeds/$t"
}

do_seeds() {
	target "$1"
	run mkdir -p "$OUT/work"
	run env FUZZ_WORK="$OUT/work/$1" "$OUT/$1" -runs=0 "$OUT/seeds/$1"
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
