#!/bin/sh
#
# SPDX-License-Identifier: BSD-2-Clause
#
# Kernel changes keep base FreeBSD's Bluetooth interfaces as they were
# (ROADMAP 3.9): every structure and message in the public headers of
# sys/netgraph/bluetooth/include keeps its size and its fields' names,
# types and offsets, and every constant keeps its value. Added records,
# constants and fields are allowed, a field only where it moves no other
# and leaves the size as it was (in padding). The changes made on purpose
# before this test, each with its record, are listed in ACCEPTED below.
# This compares freebsd/'s headers with those of the source the
# running kernel was built from (tools/source.sh), as a program built
# against /usr/include sees them, the way btsockstat includes them:
# every record laid out (clang's -fdump-record-layouts-complete) and
# every macro (cc -dM -E).
#
# usage: tools/tests/layout-test.sh
#

set -u

REPO=$(cd "$(dirname "$0")/../.." && pwd)
INC=sys/netgraph/bluetooth/include
T=$(mktemp -d)
pass=0 fail=0
trap 'rm -rf "$T"' EXIT

. "$REPO/tools/source.sh"
src_chosen "$REPO/obj/source" progs || { echo "$SRC_WHY"; exit 1; }

# Changed on purpose, each with the record that explains why: a field by
# its record and offset ("field <record> <offset> <base's> => <ours>"),
# a whole record ("record <record>"), or constants by name pattern
# ("macro <pattern>"); a tab before the reason
ACCEPTED='
field <ng_hci.h ng_hci_node_up_ep> 4 u_int16_t reserved => u_int16_t le_pkt_size	K206: the unused field carries the LE buffer size, same layout
record <ng_hci.h ng_hci_le_connection_complete_ep>	K113: Peripheral_Latency is 2 octets (Core 7.7.65.1), so the fields after it move; base misread them
macro NG_HCI_EVMSK_*	K20, K279: 15.1 has the SSP event mask bits one high; corrected as in main
macro NG_HCI_LEEVMSK_*	K163: fourteen LE event mask bits four too low in base; corrected from Core 7.8.1
'

ok() { pass=$((pass + 1)); echo "ok   $*"; }
no() { fail=$((fail + 1)); echo "FAIL $*"; }

# Every public header, in an order that compiles, after what btsockstat
# includes first
cat > "$T/abi.c" <<'EOF'
#include <sys/types.h>
#include <sys/callout.h>
#include <sys/param.h>
#include <sys/protosw.h>
#include <sys/queue.h>
#include <sys/socket.h>
#define	_WANT_SOCKET
#include <sys/socketvar.h>
#include <net/if.h>
#define	L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <netgraph/bluetooth/include/ng_bluetooth.h>
#include <netgraph/bluetooth/include/ng_hci.h>
#include <netgraph/bluetooth/include/ng_l2cap.h>
#include <netgraph/bluetooth/include/ng_btsocket.h>
#include <netgraph/bluetooth/include/ng_btsocket_hci_raw.h>
#include <netgraph/bluetooth/include/ng_btsocket_l2cap.h>
#include <netgraph/bluetooth/include/ng_btsocket_rfcomm.h>
#include <netgraph/bluetooth/include/ng_btsocket_sco.h>
#include <netgraph/bluetooth/include/ng_ubt.h>
EOF

# names file line: the name after the closing brace of the record that
# starts at the line, such as a typedef's; "anon" if there is none
name_at() {
	awk -v L="$2" 'NR >= L {
		line = $0
		sub(/\/\*.*\*\//, "", line)
		o = gsub(/\{/, "{", line); c = gsub(/\}/, "}", line)
		if (o > 0) seen = 1
		depth += o - c
		if (seen && depth <= 0) {
			# the last name before the semicolon, after any
			# __attribute__ ((packed))
			if (match(line, /[A-Za-z_][A-Za-z_0-9]*[ \t]*;/)) {
				s = substr(line, RSTART, RLENGTH)
				sub(/[ \t]*;/, "", s)
				print s
			} else
				print "anon"
			exit
		}
	}' "$1"
}

# dump side: the record layouts and macros of one side's headers, with
# unnamed records named after their typedefs and the side's path removed
dump() {
	mkdir -p "$T/$1/netgraph/bluetooth"
	cp -R "$2/$INC" "$T/$1/netgraph/bluetooth/"
	cc -Wno-#warnings -I"$T/$1" -Xclang -fdump-record-layouts-complete \
	    -fsyntax-only "$T/abi.c" > "$T/$1.raw" 2> "$T/$1.err" ||
	    return 1
	cc -Wno-#warnings -I"$T/$1" -dM -E "$T/abi.c" 2>> "$T/$1.err" |
	    sort > "$T/$1.macros" || return 1
	grep -o "(unnamed at $T/$1/[^)]*)" "$T/$1.raw" | sort -u |
	    while IFS= read -r u; do
		loc=${u#"(unnamed at "}; loc=${loc%)}
		f=${loc%:*}; f=${f%:*}
		l=${loc%:*}; l=${l##*:}
		printf 's|%s|<%s %s>|g\n' "$u" "$(basename "$f")" \
		    "$(name_at "$f" "$l")"
	    done > "$T/$1.sed"
	sed -f "$T/$1.sed" "$T/$1.raw" | sed "s|$T/$1/||g" > "$T/$1.layout"
	# One record a block, keyed by its first line
	awk '/^\*\*\* Dumping AST Record Layout/ { if (b != "") print b; b = ""; next }
	    { b = b $0 "\x01" }
	    END { if (b != "") print b }' "$T/$1.layout" |
	    sed '/^[[:space:]]*\x01*$/d' | sort -u > "$T/$1.records"
}

echo "== layouts: freebsd/ against $BASE"
if dump stock "$BASE" && dump ours "$REPO/freebsd"; then
	ok "both sides compile"
else
	no "a side does not compile:"
	sed 's/^/     /' "$T/stock.err" "$T/ours.err" | head -20
	echo "$pass passed, $fail failed"
	exit 1
fi
n=$(wc -l < "$T/stock.records" | tr -d ' ')
[ "$n" -gt 100 ] && ok "$n records in base's headers" ||
    no "only $n records found in base's headers"

# Each of base's records, by its first line, against the record of that
# name in freebsd/: the same size and alignment, and each of base's
# fields at the same offset with the same type and name. An unnamed
# record shared by several (packed ones) is matched by its whole layout.
printf '%s\n' "$ACCEPTED" | awk -F'\t' '$1 ~ /^(field|record) /' > "$T/acc.fields"
awk -v ACC="$T/acc.fields" '
function trim(x) { sub(/^[ \t]+/, "", x); sub(/[ \t]+$/, "", x); return x }
BEGIN {
	while ((getline l < ACC) > 0) {
		split(l, fa, "\t"); acc[fa[1]] = 1
	}
}
FNR == 1 { side++ }
{
	n = split($0, ln, "\001"); key = trim(substr(ln[1], index(ln[1], "|") + 1))
	if (side == 1) { stock[key] = stock[key] (stock[key] == "" ? "" : "\002") $0; next }
	ours[key] = ours[key] (ours[key] == "" ? "" : "\002") $0
}
function check(srec, orec,    sn, on, sl, ol, i, j, off, f, found, bad, msg) {
	sn = split(srec, sl, "\001"); on = split(orec, ol, "\001")
	bad = ""
	for (i = 2; i <= sn; i++) {
		if (trim(sl[i]) == "") continue
		found = 0
		for (j = 2; j <= on; j++) if (trim(ol[j]) == trim(sl[i])) { found = 1; break }
		if (found) continue
		# A field renamed on purpose
		off = trim(substr(sl[i], 1, index(sl[i], "|") - 1))
		f = trim(substr(sl[i], index(sl[i], "|") + 1))
		for (j = 2; j <= on; j++)
			if (trim(substr(ol[j], 1, index(ol[j], "|") - 1)) == off &&
			    ("field " name " " off " " f " => " \
			     trim(substr(ol[j], index(ol[j], "|") + 1))) in acc) {
				found = 1; break
			}
		if (!found) bad = bad "\n       base: " trim(sl[i])
	}
	return bad
}
END {
	for (k in stock) {
		name = k; sub(/^(struct|union) /, "", name)
		ns = split(stock[k], sr, "\002")
		if (!(k in ours)) { print "gone: " k; continue }
		if (("record " name) in acc) continue
		no_ = split(ours[k], orr, "\002")
		for (x = 1; x <= ns; x++) {
			best = ""
			for (b = 1; b <= no_; b++) {
				r = check(sr[x], orr[b])
				if (r == "") { best = "ok"; break }
				if (best == "" || length(r) < length(best)) best = r
			}
			if (best != "ok") print "changed: " k best
		}
	}
}' "$T/stock.records" "$T/ours.records" > "$T/changed" ||
    echo "the comparison itself failed" >> "$T/changed"
if [ -s "$T/changed" ]; then
	no "records changed or gone in freebsd/:"
	sed 's/^/     /' "$T/changed" | head -60
else
	ok "every record of base's headers: same size, and each field where it was"
fi

# Constants: each of base's macros with the same value, unless listed
printf '%s\n' "$ACCEPTED" | awk -F'\t' '$1 ~ /^macro /{ sub(/^macro /, "", $1); print $1 }' > "$T/acc.macros"
comm -23 "$T/stock.macros" "$T/ours.macros" | while IFS= read -r m; do
	name=$(echo "$m" | awk '{print $2}'); name=${name%%(*}
	listed=no
	while IFS= read -r pat; do
		case $name in $pat) listed=yes ;; esac
	done < "$T/acc.macros"
	[ $listed = yes ] && echo "accepted $name" >> "$T/maccepted" ||
	    echo "$m"
done > "$T/mchanged"
if [ -s "$T/mchanged" ]; then
	no "constants changed or gone in freebsd/:"
	sed 's/^/     /' "$T/mchanged" | head -40
else
	ok "every constant of base's headers the same" \
	    "($(wc -l < "$T/maccepted" 2>/dev/null | tr -d ' ' || echo 0) changed on purpose, listed)"
fi
added=$(comm -13 "$T/stock.records" "$T/ours.records" | wc -l | tr -d ' ')
echo "     ($added records and" \
    "$(comm -13 "$T/stock.macros" "$T/ours.macros" | wc -l | tr -d ' ')" \
    "constants added)"

echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
