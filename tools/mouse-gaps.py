#!/usr/bin/env python3
#-
# SPDX-License-Identifier: BSD-2-Clause
#
# Copyright (c) 2026 fbsd-bt-update contributors
#
# Measures how evenly a Bluetooth mouse's reports arrive (task S2): reads
# the mouse's evdev nodes for a number of seconds and prints the gaps
# between its reports.  It only reads; it does not grab the device, so the
# pointer keeps working.  Run it as a user allowed to read /dev/input (on
# FreeBSD, the group games), while moving the mouse steadily:
#
#	python3 -I tools/mouse-gaps.py ID seconds
#
# ID is the device's ID as "btctl devices" shows it, or its start.  Its
# nodes are found through kern.evdev.input.N.uniq, which holds the ID
# followed by "-" and the instance.  A device may have several (pointer,
# keyboard, media keys): all are read, and the one with movement (EV_REL)
# is measured.
#
# From FreeBSD's sys/dev/evdev/input.h and input-event-codes.h
# (BSD-2-Clause; PROVENANCE.md, K388): struct input_event is a struct
# timeval (time_t, then suseconds_t, a long), then uint16_t type, uint16_t
# code and int32_t value; EV_SYN is 0x00, EV_REL 0x02, SYN_REPORT 0 and
# SYN_DROPPED 3.
# One SYN_REPORT ends each report.  The time is the kernel's, set when the
# event is pushed, so after bluetoothd has written the report to bthid.

import os
import select
import struct
import subprocess
import sys
import time

EVENT = struct.Struct("@qlHHi")		# native layout, as in input.h
EV_SYN, EV_REL, SYN_REPORT, SYN_DROPPED = 0x00, 0x02, 0, 3


def find_nodes(dev_id):
	out = subprocess.run(["sysctl", "kern.evdev.input"], capture_output=True,
	    text=True).stdout
	found = []
	for line in out.splitlines():
		name, _, value = line.partition(": ")
		parts = name.split(".")
		if len(parts) == 5 and parts[4] == "uniq" and \
		    value.startswith(dev_id):
			found.append((parts[3], value))
	if not found or len({v for _, v in found}) != 1:
		sys.exit("%d devices match %r: %s" % (len({v for _, v in found}),
		    dev_id, ", ".join(sorted({v for _, v in found})) or "none"))
	return ["/dev/input/event" + n for n, _ in found], found[0][1]


def pct(sorted_ms, p):
	return sorted_ms[min(len(sorted_ms) - 1, int(len(sorted_ms) * p))]


def main():
	if len(sys.argv) != 3:
		sys.exit("usage: mouse-gaps.py ID seconds")
	paths, uniq = find_nodes(sys.argv[1])
	secs = float(sys.argv[2])
	nodes = {}
	for p in paths:
		fd = os.open(p, os.O_RDONLY | os.O_NONBLOCK)
		nodes[fd] = {"path": p, "buf": b"", "times": [], "rel": False,
		    "dropped": 0}
	print("%s, %d nodes, %g s; move the mouse now" % (uniq, len(nodes),
	    secs), flush=True)
	end = time.monotonic() + secs
	while True:
		left = end - time.monotonic()
		if left <= 0:
			break
		r, _, _ = select.select(list(nodes), [], [], left)
		for fd in r:
			n = nodes[fd]
			try:
				n["buf"] += os.read(fd, EVENT.size * 64)
			except BlockingIOError:
				continue
			while len(n["buf"]) >= EVENT.size:
				sec, usec, typ, code, _ = EVENT.unpack_from(n["buf"])
				n["buf"] = n["buf"][EVENT.size:]
				if typ == EV_REL:
					n["rel"] = True
				elif typ == EV_SYN and code == SYN_REPORT:
					n["times"].append(sec + usec / 1e6)
				elif typ == EV_SYN and code == SYN_DROPPED:
					n["dropped"] += 1
	for fd in nodes:
		os.close(fd)
	moving = [n for n in nodes.values() if n["rel"]]
	if len(moving) != 1:
		sys.exit("%d nodes had movement: was the mouse moved?" %
		    len(moving))
	times, dropped = moving[0]["times"], moving[0]["dropped"]
	print("measured %s" % moving[0]["path"])
	if len(times) < 2:
		sys.exit("%d reports: too few to measure" % len(times))
	gaps = [(times[i] - times[i - 1]) * 1000 for i in range(1, len(times))]
	s = sorted(gaps)
	print("reports %d, gaps %d, dropped %d; first at %.3f (epoch)" %
	    (len(times), len(gaps), dropped, times[0]))
	print("gap ms: median %.1f, 95%% %.1f, 99%% %.1f, largest %.1f" %
	    (pct(s, 0.5), pct(s, 0.95), pct(s, 0.99), s[-1]))
	print("over 50 ms: %d, over 100 ms: %d" %
	    (sum(g > 50 for g in gaps), sum(g > 100 for g in gaps)))
	for i, g in enumerate(gaps):
		if g > 50:
			print("  %.1f ms at %.2f s" % (g, times[i] - times[0]))


main()
