/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 fbsd-bt-update contributors
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * A libFuzzer target for sdp.c's client (task H2a, D507): one query for
 * the HID service, as the Classic engine makes it, fed the fuzzer's
 * input as the server's responses.
 *
 * Input: one octet of mode, then PDUs, each a 2-octet big-endian length
 * and its bytes.  Mode bit 0 set: each PDU's TransactionID is replaced
 * with the one the query last sent, so the input gets past that check
 * to the parsing; clear: left as given, so the check itself is tried.
 * Whatever the query hands to done() goes through sdp_read_hid() and
 * sdp_read_pnp(); a usable HID record is saved and restored, and must
 * come back the same (abort() otherwise: a finding).
 */

#include <sys/param.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "clock.h"
#include "sdp.h"

int	LLVMFuzzerTestOneInput(const uint8_t *, size_t);

/* As classic_conn.c asks (hid_ranges, SDP_MTU). */
static const uint32_t ranges[] = {
	(uint32_t)SDP_ATTR_PROTOCOLS << 16 | SDP_ATTR_PROTOCOLS,
	(uint32_t)SDP_ATTR_MORE_PROTOCOLS << 16 | SDP_ATTR_MORE_PROTOCOLS,
	(uint32_t)SDP_ATTR_HID_PARSER_VERSION << 16 | SDP_ATTR_HID_BOOT,
};
#define	IMTU	672

/* The test clock (built with CLOCK_TESTING), so a timeout is certain. */
static time_t now = 1000;

static time_t
f_clock(void)
{

	return (now);
}

static struct {
	uint8_t	 tid[2];	/* of the last request sent */
	bool	 done;
} t;

static int
f_send(void *arg __unused, const uint8_t *pdu, size_t len)
{

	if (len < 3)
		abort();	/* sdp.c sent no header */
	memcpy(t.tid, pdu + 1, 2);
	return (0);
}

static void
same_hid(const struct sdp_hid *a, const struct sdp_hid *b)
{

	if (a->control_psm != b->control_psm ||
	    a->interrupt_psm != b->interrupt_psm ||
	    a->parser_version != b->parser_version ||
	    a->subclass != b->subclass || a->country != b->country ||
	    a->virtual_cable != b->virtual_cable ||
	    a->reconnect_initiate != b->reconnect_initiate ||
	    a->battery_power != b->battery_power ||
	    a->normally_connectable != b->normally_connectable ||
	    a->boot_device != b->boot_device ||
	    a->supervision_timeout != b->supervision_timeout ||
	    a->descriptor_len != b->descriptor_len ||
	    memcmp(a->descriptor, b->descriptor, a->descriptor_len) != 0)
		abort();
}

static void
f_done(void *arg __unused, int error, const uint8_t *lists, size_t len)
{
	static uint8_t saved[SDP_SAVED_MAX];
	struct sdp_hid h, r;
	struct sdp_pnp p;
	size_t n;

	t.done = true;
	if (error != 0)
		return;
	(void)sdp_read_pnp(lists, len, &p);
	if (sdp_read_hid(lists, len, &h) != 0)
		return;
	/* A usable record always fits (sdp.h). */
	if ((n = sdp_hid_save(&h, saved, sizeof(saved))) == 0)
		abort();
	if (sdp_hid_restore(saved, n, &r) != 0)
		abort();
	same_hid(&h, &r);
}

static const struct sdp_ops ops = { f_send, f_done };

int
LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static uint8_t pdu[65536];
	struct sdp_query *q;
	size_t len;
	bool fix;

	if (size < 1)
		return (0);
	fix = (data[0] & 1) != 0;
	data++;
	size--;
	memset(&t, 0, sizeof(t));
	clock_s_fn = f_clock;
	if ((q = sdp_query_new(&ops, NULL, IMTU, SDP_UUID_HID, ranges,
	    nitems(ranges))) == NULL)
		return (0);
	if (sdp_query_start(q) != 0)
		abort();	/* send() never fails here */
	while (!t.done && size >= 2) {
		len = (size_t)data[0] << 8 | data[1];
		data += 2;
		size -= 2;
		if (len > size)
			len = size;
		/* A copy, so the fuzzer's buffer stays its own. */
		memcpy(pdu, data, len);
		if (fix && len >= 3)
			memcpy(pdu + 1, t.tid, 2);
		sdp_query_input(q, pdu, len);
		data += len;
		size -= len;
	}
	if (!t.done) {
		now += SDP_TIMEOUT;
		sdp_query_timeout(q);
		now -= SDP_TIMEOUT;
		if (!t.done)
			abort();	/* a query must end on its timeout */
	}
	sdp_query_free(q);
	return (0);
}
