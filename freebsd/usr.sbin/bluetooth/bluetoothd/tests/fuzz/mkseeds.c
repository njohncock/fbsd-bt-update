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
 * Makes the starting inputs of the fuzz targets (tasks H2a, D507, and
 * H2b, D521), each in DIR/TARGET, the folders already made:
 *	mkseeds DIR
 * fuzz_sdp_answer: the DualSense's HID record as sdp_test builds it
 * (ds_desc.h), in one response, in continuations, with a PnP record
 * after it, and an SDP_ErrorResponse.  fuzz_sdp_saved: its saved form,
 * after a mode octet of 1.  fuzz_hid_map: each Report Map of
 * hid_maps.h and the DualSense's, with a report of zeros and one of
 * ones for each of its input report IDs (none for a refused map).
 * fuzz_gatt (H2c, D527): what the tests' simulated mouse (simdev.c,
 * simmouse.c) answers to HOGP's setup, then a notification, an
 * indication and a request from it; once as sent and once with each
 * response's opcode as 0xFF, Error Responses kept as they are.
 * fuzz_hogp_cache: the cache HOGP then makes, after a mode octet of 1.
 * fuzz_smp (H2d, D535): for each IO capability of the Peripheral, legacy
 * and Secure Connections, the five setting octets with nothing altered.
 * fuzz_le_scan and fuzz_classic_scan (H2e, D546): reports and inquiry
 * results, described and raw, with the scan turned off and on and the
 * clock moved on, from invented devices.  fuzz_le_hci and
 * fuzz_classic_hci (H2f, D551): an LE reconnection to a saved device,
 * encrypted, and an LE pairing left to time out; a Classic pairing by
 * numeric comparison to its end, a Classic connection to a saved device,
 * and the same with a key of 7 octets, refused; a window for a pairing
 * the device starts (G14), which device 4 uses, and one nobody uses.
 * fuzz_client (H2g,
 * D556): hello and the list of devices, with one preloaded; a scan
 * finding a device, then connected; a pairing with a code shown; a View
 * client refused a scan, a forget and a change of name; a Control
 * member giving a device an alias with a control character in it; hello
 * in two pieces, then four raw octets.  fuzz_device_file (H2h, D563):
 * LE, Classic and dual devices as device_store_format() writes them, a
 * newer version's file, and adapter files of versions 0 and 1.
 * fuzz_store_dir (H2h): folders for each case of docs/store.md section
 * 4: usable devices with an adapter file, a cache and an SDP record;
 * temporary files, one a folder and one a link; damaged device and
 * adapter files; a newer version; two files with one address, at
 * different times and at the same time; files open to others, a folder
 * and a link by a device's name; caches too long and empty; a folder
 * read first as another user.
 * No real address or key is in any: the few in them are made up.
 */

#include <sys/param.h>
#include <sys/endian.h>

#include <err.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "device_store.h"
#include "gatt.h"
#include "hid_release.h"
#include "hogp.h"
#include "sdp.h"

#include "../simdev.h"
#include "../simmouse.h"

#include "../ds_desc.h"
#include "../hid_maps.h"

struct buf {
	uint8_t	b[16384];
	size_t	n;
};

static void
put(struct buf *b, const void *p, size_t n)
{

	if (b->n + n > sizeof(b->b))
		errx(1, "a seed too big");
	memcpy(b->b + b->n, p, n);
	b->n += n;
}

static void
put8(struct buf *b, uint8_t v)
{

	put(b, &v, 1);
}

static void
put16(struct buf *b, uint16_t v)
{
	uint8_t x[2];

	be16enc(x, v);
	put(b, x, 2);
}

static void
u8(struct buf *b, uint8_t v)
{

	put8(b, SDP_DE_UINT << 3 | 0);
	put8(b, v);
}

static void
u16(struct buf *b, uint16_t v)
{

	put8(b, SDP_DE_UINT << 3 | 1);
	put16(b, v);
}

static void
uuid(struct buf *b, uint16_t v)
{

	put8(b, SDP_DE_UUID << 3 | 1);
	put16(b, v);
}

static void
boolean(struct buf *b, bool v)
{

	put8(b, SDP_DE_BOOL << 3);
	put8(b, v ? 1 : 0);
}

/* A sequence or text header with a 16-bit length, filled in by close_. */
static size_t
open_(struct buf *b, uint8_t type)
{

	put8(b, type << 3 | 6);
	put16(b, 0);
	return (b->n);
}

static void
close_(struct buf *b, size_t at)
{

	be16enc(b->b + at - 2, (uint16_t)(b->n - at));
}

/* ((L2CAP, psm), (HIDP)) */
static void
stack(struct buf *b, uint16_t psm)
{
	size_t s, d;

	s = open_(b, SDP_DE_SEQ);
	d = open_(b, SDP_DE_SEQ);
	uuid(b, SDP_UUID_L2CAP);
	u16(b, psm);
	close_(b, d);
	d = open_(b, SDP_DE_SEQ);
	uuid(b, SDP_UUID_HIDP);
	close_(b, d);
	close_(b, s);
}

static void
hid_record(struct buf *b)
{
	size_t r, l, d, x;

	r = open_(b, SDP_DE_SEQ);
	u16(b, SDP_ATTR_PROTOCOLS);
	stack(b, 0x0011);
	u16(b, SDP_ATTR_MORE_PROTOCOLS);
	l = open_(b, SDP_DE_SEQ);
	stack(b, 0x0013);
	close_(b, l);
	u16(b, SDP_ATTR_HID_PARSER_VERSION);
	u16(b, 0x0111);
	u16(b, SDP_ATTR_HID_SUBCLASS);
	u8(b, 0x08);
	u16(b, SDP_ATTR_HID_COUNTRY);
	u8(b, 0x00);
	u16(b, SDP_ATTR_HID_VIRTUAL_CABLE);
	boolean(b, true);
	u16(b, SDP_ATTR_HID_RECONNECT);
	boolean(b, true);
	u16(b, SDP_ATTR_HID_DESCRIPTORS);
	l = open_(b, SDP_DE_SEQ);
	d = open_(b, SDP_DE_SEQ);
	u8(b, 0x22);
	x = open_(b, SDP_DE_TEXT);
	put(b, ds_desc, sizeof(ds_desc));
	close_(b, x);
	close_(b, d);
	close_(b, l);
	u16(b, SDP_ATTR_HID_BATTERY);
	boolean(b, true);
	u16(b, SDP_ATTR_HID_SUPERVISION);
	u16(b, 0x0c80);
	u16(b, SDP_ATTR_HID_CONNECTABLE);
	boolean(b, false);
	u16(b, SDP_ATTR_HID_BOOT);
	boolean(b, false);
	close_(b, r);
}

/* A PnP Information record (DI 5), made up: vendor 0x1234 of the SIG. */
static void
pnp_record(struct buf *b)
{
	size_t r;

	r = open_(b, SDP_DE_SEQ);
	u16(b, SDP_ATTR_PNP_VENDOR);
	u16(b, 0x1234);
	u16(b, SDP_ATTR_PNP_PRODUCT);
	u16(b, 0x5678);
	u16(b, SDP_ATTR_PNP_VERSION);
	u16(b, 0x0100);
	u16(b, SDP_ATTR_PNP_PRIMARY);
	boolean(b, true);
	u16(b, SDP_ATTR_PNP_SOURCE);
	u16(b, 0x0001);
	close_(b, r);
}

/* One response PDU, its length first, as fuzz_sdp_answer reads it. */
static void
response(struct buf *out, const uint8_t *lists, size_t count, uint8_t cont)
{
	size_t plen;

	plen = 2 + count + 1 + (cont != 0 ? 1 : 0);
	put16(out, (uint16_t)(5 + plen));
	put8(out, SDP_SERVICE_SEARCH_ATTR_RSP);
	put16(out, 0);		/* TransactionID, set by the target */
	put16(out, (uint16_t)plen);
	put16(out, (uint16_t)count);
	put(out, lists, count);
	if (cont != 0) {
		put8(out, 1);
		put8(out, cont);
	} else
		put8(out, 0);
}

static void
save(const char *dir, const char *name, const struct buf *b)
{
	char path[1024];
	FILE *f;

	if ((size_t)snprintf(path, sizeof(path), "%s/%s", dir, name) >=
	    sizeof(path))
		errx(1, "%s: path too long", name);
	if ((f = fopen(path, "w")) == NULL)
		err(1, "%s", path);
	if (fwrite(b->b, 1, b->n, f) != b->n || fclose(f) != 0)
		err(1, "%s", path);
}

#define	SEED_REPORT	64	/* octets of each report in a map's seed */

/*
 * A Report Map's seed: the map, then two reports for each input ID; only
 * the map for one hid_release_check() refuses (the DualSense's, D141).
 */
static void
map_seed(const char *dir, const char *name, const uint8_t *rmap,
    size_t len)
{
	static struct buf out;
	struct hid_release_info info;
	uint8_t r[SEED_REPORT];
	int j, k;

	if (hid_release_check(rmap, len, &info) != 0)
		info.ninput = 0;
	out.n = 0;
	put16(&out, (uint16_t)len);
	put(&out, rmap, len);
	for (j = 0; j < info.ninput; j++)
		for (k = 0; k < 2; k++) {
			memset(r, k == 0 ? 0x00 : 0xff, sizeof(r));
			if (info.ids)
				r[0] = info.input[j];
			put16(&out, sizeof(r));
			put(&out, r, sizeof(r));
		}
	save(dir, name, &out);
}

/* HOGP against the simulated mouse: its PDUs to the client, in order. */
static struct {
	uint8_t	 q[64][ATT_MAX_PDU];	/* the client's, not yet answered */
	size_t	 qlen[64];
	int	 head, tail;
	bool	 ready;
} g;

static int
g_send(void *arg __unused, const uint8_t *pdu, size_t len)
{

	if ((g.tail + 1) % 64 == g.head || len > ATT_MAX_PDU)
		errx(1, "the client's queue is full");
	memcpy(g.q[g.tail], pdu, len);
	g.qlen[g.tail] = len;
	g.tail = (g.tail + 1) % 64;
	return (0);
}

static void
g_ready(void *arg __unused, int error)
{

	if (error != 0)
		errx(1, "HOGP against the simulated mouse: error %d", error);
	g.ready = true;
}

static void
g_input(void *arg __unused, int index __unused,
    const uint8_t *report __unused, size_t len __unused)
{
}

static const struct gatt_ops g_gops = { g_send, NULL };
static const struct hogp_ops g_hops = { g_ready, g_input, NULL };

/* A response other than an Error Response, which 0xFF cannot stand for. */
static bool
g_is_response(uint8_t op)
{

	return (op != ATT_ERROR_RSP && op <= 0x21 && (op & 1) != 0 &&
	    op != ATT_HANDLE_VALUE_NTF && op != ATT_HANDLE_VALUE_IND);
}

static void
gatt_seeds(const char *gdir, const char *cdir)
{
	static struct buf out[2], cache;
	struct gatt_client *gc;
	struct hogp *h;
	uint8_t r[ATT_MAX_PDU], extra[3][16];
	size_t n, len, xlen[3];
	int k;

	simmouse();
	if ((gc = gatt_new(&g_gops, NULL, GATT_DEFAULT_MTU, "seed",
	    0x0000)) == NULL || (h = hogp_new(gc, &g_hops, NULL)) == NULL)
		errx(1, "no GATT client");
	out[0].n = out[1].n = 0;
	put8(&out[0], 1);
	put8(&out[1], 1);
	if (hogp_start(h) != 0)
		errx(1, "HOGP does not start");
	while (g.head != g.tail) {
		len = g.qlen[g.head];
		n = simdev_answer(g.q[g.head], len, r);
		g.head = (g.head + 1) % 64;
		if (n == 0)
			continue;
		for (k = 0; k < 2; k++) {
			put16(&out[k], (uint16_t)n);
			put8(&out[k], k == 1 && g_is_response(r[0]) ? 0xff :
			    r[0]);
			put(&out[k], r + 1, n - 1);
		}
		gatt_input(gc, r, n);
	}
	if (!g.ready)
		errx(1, "HOGP against the simulated mouse did not finish");
	/* A notification and an indication of Report 0, a request. */
	extra[0][0] = ATT_HANDLE_VALUE_NTF;
	extra[1][0] = ATT_HANDLE_VALUE_IND;
	for (k = 0; k < 2; k++) {
		le16enc(&extra[k][1], h_report[0]);
		memset(&extra[k][3], 0x01, 4);
		xlen[k] = 7;
	}
	extra[2][0] = ATT_READ_BY_TYPE_REQ;	/* Device Name, 0x2A00 */
	le16enc(&extra[2][1], 0x0001);
	le16enc(&extra[2][3], 0xffff);
	le16enc(&extra[2][5], 0x2a00);
	xlen[2] = 7;
	for (k = 0; k < 3; k++) {
		put16(&out[0], (uint16_t)xlen[k]);
		put(&out[0], extra[k], xlen[k]);
		put16(&out[1], (uint16_t)xlen[k]);
		put(&out[1], extra[k], xlen[k]);
	}
	save(gdir, "mouse", &out[0]);
	save(gdir, "mouse_ff", &out[1]);

	cache.n = 0;
	put8(&cache, 1);	/* mode: the FNV-1 made right */
	if (!hogp_discovered(h) ||
	    (n = hogp_cache(h, cache.b + 1, sizeof(cache.b) - 1)) == 0)
		errx(1, "no HOGP cache");
	cache.n = 1 + n;
	save(cdir, "mouse", &cache);
	hogp_free(h);
	gatt_free(gc);
}

/* A seed given as its octets. */
static void
raw_seed(const char *dir, const char *name, const uint8_t *p, size_t n)
{
	static struct buf b;

	b.n = 0;
	put(&b, p, n);
	save(dir, name, &b);
}

/* Each target's octets: see fuzz_le_scan.c and fuzz_classic_scan.c. */
static void
scan_seeds(const char *le, const char *cl)
{
	/* Flags, Appearance (a mouse), Complete Local Name */
	static const uint8_t ad[] = { 2, 0x01, 0x06, 3, 0x19, 0xc2, 0x03,
	    6, 0x09, 'M', 'o', 'u', 's', 'e' };
	static const uint8_t eir[] = { 2, 0x01, 0x1a, 8, 0x09, 'S', 'p',
	    'e', 'a', 'k', 'e', 'r' };
	uint8_t b[256];
	size_t n;

	/* Described legacy: a report, off, one ignored, on, the clock */
	n = 0;
	b[n++] = 0x01;
	b[n++] = 0, b[n++] = 0;			/* one report */
	b[n++] = 0x00, b[n++] = 1, b[n++] = 7, b[n++] = 0xc4;
	b[n++] = sizeof(ad);
	memcpy(b + n, ad, sizeof(ad)), n += sizeof(ad);
	b[n++] = 5;
	b[n++] = 0, b[n++] = 0;
	b[n++] = 0x00, b[n++] = 0, b[n++] = 8, b[n++] = 0xb0, b[n++] = 0;
	b[n++] = 5;
	b[n++] = 6, b[n++] = 50;
	/* Two reports: a scan response with the name, one with nothing */
	b[n++] = 0, b[n++] = 1;
	b[n++] = 0x04, b[n++] = 1, b[n++] = 7, b[n++] = 0xc0;
	b[n++] = sizeof(ad);
	memcpy(b + n, ad, sizeof(ad)), n += sizeof(ad);
	b[n++] = 0x03, b[n++] = 0, b[n++] = 9, b[n++] = 0xa0, b[n++] = 0;
	raw_seed(le, "legacy", b, n);

	/* Described extended: one legacy ADV_IND, one extended */
	n = 0;
	b[n++] = 0x03;
	b[n++] = 3, b[n++] = 1;			/* two reports */
	b[n++] = 0x13, b[n++] = 0x00, b[n++] = 1, b[n++] = 7, b[n++] = 0xc4;
	b[n++] = sizeof(ad);
	memcpy(b + n, ad, sizeof(ad)), n += sizeof(ad);
	b[n++] = 0x00, b[n++] = 0x00, b[n++] = 0, b[n++] = 8, b[n++] = 0x7f;
	b[n++] = sizeof(ad);
	memcpy(b + n, ad, sizeof(ad)), n += sizeof(ad);
	b[n++] = 5, b[n++] = 5;
	b[n++] = 6, b[n++] = 10;
	raw_seed(le, "extended", b, n);

	/* Raw legacy: Num_Reports, then each field of the one report */
	n = 0;
	b[n++] = 0x00;
	b[n++] = 0, b[n++] = (uint8_t)(11 + sizeof(ad));
	b[n++] = 1, b[n++] = 0x00, b[n++] = 0x01;
	b[n++] = 7, b[n++] = 1, b[n++] = 2, b[n++] = 3, b[n++] = 4;
	b[n++] = 5;
	b[n++] = sizeof(ad);
	memcpy(b + n, ad, sizeof(ad)), n += sizeof(ad);
	b[n++] = 0xc4;
	raw_seed(le, "legacy_raw", b, n);

	/* Described Classic: two results, the inquiry over, two names */
	n = 0;
	b[n++] = 0x01;
	b[n++] = 0, b[n++] = 1;			/* two responses */
	b[n++] = 1, b[n++] = 1, b[n++] = 0x04, b[n++] = 0x23, b[n++] = 0xce;
	b[n++] = 2, b[n++] = 1, b[n++] = 0x14, b[n++] = 0x56, b[n++] = 0xba;
	b[n++] = 3, b[n++] = 0;
	b[n++] = 2, b[n++] = 0, b[n++] = 1, b[n++] = 7;
	memcpy(b + n, "Speaker", 7), n += 7;
	b[n++] = 2, b[n++] = 0x04, b[n++] = 2, b[n++] = 0;
	b[n++] = 5;
	b[n++] = 0, b[n++] = 0;			/* while off: ignored */
	b[n++] = 3, b[n++] = 1, b[n++] = 0x04, b[n++] = 0x00, b[n++] = 0xc0;
	b[n++] = 5;
	b[n++] = 1, b[n++] = 4, b[n++] = 1, b[n++] = 0xc4;
	b[n++] = sizeof(eir);
	memcpy(b + n, eir, sizeof(eir)), n += sizeof(eir);
	b[n++] = 3, b[n++] = 0;
	b[n++] = 6, b[n++] = 200;
	raw_seed(cl, "described", b, n);

	/* Raw Classic: one Inquiry Result with RSSI, Inquiry Complete */
	n = 0;
	b[n++] = 0x00;
	b[n++] = 0, b[n++] = 15;
	b[n++] = 1;
	b[n++] = 1, b[n++] = 2, b[n++] = 3, b[n++] = 4, b[n++] = 5;
	b[n++] = 6;
	b[n++] = 1, b[n++] = 0, b[n++] = 0x04, b[n++] = 0x04, b[n++] = 0x24;
	b[n++] = 0x00, b[n++] = 0x00, b[n++] = 0xc4;
	b[n++] = 3, b[n++] = 1, b[n++] = 0;
	raw_seed(cl, "raw", b, n);
}

/* Each target's octets: see fuzz_le_hci.c and fuzz_classic_hci.c. */
static void
hci_seeds(const char *le, const char *cl)
{
	/* Connect device 1; linked; encrypted; dropped */
	static const uint8_t le_reconnect[] = { 0x00, 0x00, 0x00,
	    0x02, 0x00, 0x00, 0x00, 0x00, 0x00,
	    0x02, 0x03, 0x00, 0x00, 0x00, 0x01,
	    0x02, 0x02, 0x00, 0x00, 0x00, 0x13 };
	/* Pair device 2; linked; the reconnect list; 51 s, past 30 s */
	static const uint8_t le_pair[] = { 0x00, 0x81, 0x01,
	    0x02, 0x00, 0x01, 0x00, 0x00, 0x00,
	    0x00, 0x05, 0x0f,
	    0x05, 0xff, 0x05, 0xff };
	/* Pair device 4: linked, Link Key Request, IO Capability */
	/* Request and Response (DisplayYesNo, MITM), the number, yes, */
	/* Simple Pairing Complete, the key, authenticated, dropped */
	static const uint8_t cl_pair[] = { 0x00, 0x80, 0x03,
	    0x02, 0x00, 0x03, 0x00, 0x00, 0x00,
	    0x02, 0x0a, 0x03, 0x00, 0x00, 0x00,
	    0x02, 0x0b, 0x03, 0x00, 0x00, 0x00,
	    0x02, 0x06, 0x03, 0x00, 0x00, 0x0d,
	    0x02, 0x07, 0x03, 0x00, 0x00, 0x00,
	    0x00, 0x81, 0x03,
	    0x02, 0x09, 0x03, 0x00, 0x00, 0x00,
	    0x02, 0x05, 0x03, 0x00, 0x00, 0x07,
	    0x02, 0x02, 0x03, 0x00, 0x00, 0x00,
	    0x02, 0x01, 0x03, 0x00, 0x00, 0x13 };
	/* Connect device 1: linked, its key asked, authenticated, */
	/* encrypted, its key size read; then disconnected */
	static const uint8_t cl_connect[] = { 0x00, 0x04, 0x00,
	    0x02, 0x00, 0x00, 0x00, 0x00, 0x00,
	    0x02, 0x0a, 0x00, 0x00, 0x00, 0x00,
	    0x02, 0x02, 0x00, 0x00, 0x00, 0x00,
	    0x02, 0x03, 0x00, 0x00, 0x00, 0x01,
	    0x00, 0x05, 0x00,
	    0x02, 0x01, 0x00, 0x00, 0x00, 0x13 };
	/* The same, the key size answered as 7 for handle 1 */
	static const uint8_t cl_short[] = { 0x00, 0x04, 0x00,
	    0x02, 0x00, 0x00, 0x00, 0x00, 0x00,
	    0x02, 0x0a, 0x00, 0x00, 0x00, 0x00,
	    0x02, 0x02, 0x00, 0x00, 0x00, 0x00,
	    0x04, 0x05, 0x03, 0x01, 0x00, 0x07,
	    0x02, 0x03, 0x00, 0x00, 0x00, 0x01,
	    0x02, 0x01, 0x00, 0x00, 0x00, 0x05 };
	/* G14: a 60 s window, a display; device 4 links, its key asked, */
	/* its IO Capability Response (DisplayYesNo, general bonding and */
	/* MITM) and Request; 3.1 s for its name; the number, yes; Simple */
	/* Pairing Complete, a P-256 key; the window past 30.72 s */
	static const uint8_t cl_incoming[] = { 0x00, 0xc7, 0x1d,
	    0x02, 0x00, 0x03, 0x00, 0x00, 0x00,
	    0x02, 0x0a, 0x03, 0x00, 0x00, 0x00,
	    0x02, 0x06, 0x03, 0x00, 0x00, 0x15,
	    0x02, 0x0b, 0x03, 0x00, 0x00, 0x00,
	    0x05, 0x1f,
	    0x02, 0x07, 0x03, 0x00, 0x00, 0x00,
	    0x00, 0x81, 0x03,
	    0x02, 0x09, 0x03, 0x00, 0x00, 0x00,
	    0x02, 0x05, 0x03, 0x00, 0x00, 0x08,
	    0x05, 0xff, 0x05, 0xff };
	/* A 31 s window nobody uses */
	static const uint8_t cl_window[] = { 0x00, 0xc7, 0x00,
	    0x05, 0xff, 0x05, 0xff };

	raw_seed(le, "reconnect", le_reconnect, sizeof(le_reconnect));
	raw_seed(le, "pair_timeout", le_pair, sizeof(le_pair));
	raw_seed(cl, "pair", cl_pair, sizeof(cl_pair));
	raw_seed(cl, "connect", cl_connect, sizeof(cl_connect));
	raw_seed(cl, "short_key", cl_short, sizeof(cl_short));
	raw_seed(cl, "incoming", cl_incoming, sizeof(cl_incoming));
	raw_seed(cl, "window", cl_window, sizeof(cl_window));
}

#define	HELLO(id)	0x01, 0x00, 0x00, id, 0x01, 0x00, \
			0x00, 0x00, 0x00, 0x00, 0x00, 0x00
#define	DEVICES(id)	0x01, 0x00, 0x02, id, 0x00, 0x00, 0x00
#define	SCAN(id)	0x01, 0x00, 0x06, id, 0x00, 0x00, 0x00

static void
client_seeds(const char *dir)
{
	static const uint8_t hello_devices[] = { 0x01, 0x00, 0x00,
	    HELLO(1), DEVICES(2) };
	/* The scan started; found "Mouse"; connected to it, done */
	static const uint8_t scan_connect[] = { 0x00, 0x00, 0x00,
	    HELLO(1), SCAN(2), 0x03, 0x01, 0x00, 0x00,
	    0x03, 0x00, 0x00, 0x05, 'M', 'o', 'u', 's', 'e',
	    0x01, 0x00, 0x07, 0x03, 0x01, 0x00, 0xc0, 0x00,
	    0x03, 0x01, 0x02, 0x00 };
	/* The scan started; found "Keys"; paired, a code shown, its */
	/* keys, done */
	static const uint8_t pair[] = { 0x00, 0x00, 0x00,
	    HELLO(1), SCAN(2), 0x03, 0x01, 0x00, 0x00,
	    0x03, 0x00, 0x40, 0x04, 'K', 'e', 'y', 's',
	    0x01, 0x00, 0x0c, 0x03, 0x0f, 0x00, 0xc0, 0x01, 0x00, 0x01, 0x00,
	    0x03, 0x02, 0x00, 0x00, 0x00, 0x00, 0x2a,
	    0x03, 0x03, 0x00, 0x01,
	    0x03, 0x01, 0x01, 0x00 };
	/* View: the list, then scan, forget and a new name, refused */
	static const uint8_t view[] = { 0x01, 0x00, 0x02,
	    HELLO(1), DEVICES(2), SCAN(3),
	    0x01, 0x00, 0x0a, 0x04, 0x01, 0x00, 0xc0, 0x00,
	    0x01, 0x00, 0x04, 0x05, 0x04, 0x00, 0x03, 'B', 'a', 'd', 0x00 };
	/* Control by the group: an alias "Desk" and a control character */
	static const uint8_t alias[] = { 0x01, 0x00, 0x01,
	    HELLO(1), DEVICES(2),
	    0x01, 0x00, 0x09, 0x03, 0x03, 0x00, 0xc0,
	    0x05, 'D', 'e', 's', 'k', 0x01, 0x00,
	    DEVICES(4) };
	/* hello in two pieces; four octets that are no nvlist */
	static const uint8_t pieces_raw[] = { 0x00, 0x00, 0x00,
	    0x01, 0x00, 0x00, 0x01, 0x01, 0x00,
	    0x00, 0x00, 0x00, 0x00, 0x00, 0x02,
	    0x02, 0x00, 0x00, 0x04, 0xde, 0xad, 0xbe, 0xef };

	raw_seed(dir, "hello_devices", hello_devices, sizeof(hello_devices));
	raw_seed(dir, "scan_connect", scan_connect, sizeof(scan_connect));
	raw_seed(dir, "pair", pair, sizeof(pair));
	raw_seed(dir, "view", view, sizeof(view));
	raw_seed(dir, "alias", alias, sizeof(alias));
	raw_seed(dir, "pieces_raw", pieces_raw, sizeof(pieces_raw));
}

/* A device or adapter file, after fuzz_device_file's mode octet */
static void
text_seed(const char *dir, const char *name, uint8_t mode, const char *t,
    int n)
{
	struct buf b;

	if (n < 0)
		errx(1, "%s: not formatted", name);
	b.n = 0;
	put8(&b, mode);
	put(&b, t, (size_t)n);
	save(dir, name, &b);
}

static void
device_file_seeds(const char *dir)
{
	static const char newer[] = "bluetooth-device 1\naddress "
	    "00:22:33:44:55:06 public\nfuture yes\nend\n";
	struct device_store_device d;
	struct device_store_adapter a;
	char t[DEVICE_STORE_FILE_MAX + 1];

	memset(&d, 0, sizeof(d));
	d.addr[5] = 0xc6;
	d.addr_type = DEVICE_STORE_ADDR_RANDOM_STATIC;
	d.transport = DEVICE_STORE_LE;
	memcpy(d.name, "Mouse", d.name_len = 5);
	strlcpy(d.kind, "hid", sizeof(d.kind));
	d.reconnect = 1;
	d.ltk.have = d.irk.have = 1;
	memset(d.ltk.key, 0x71, sizeof(d.ltk.key));
	memset(d.irk.key, 0x72, sizeof(d.irk.key));
	d.ltk.size = 16;
	d.ltk.sc = d.ltk.authenticated = 1;
	text_seed(dir, "le", 0, t, device_store_format(&d, t, sizeof(t)));

	memset(&d, 0, sizeof(d));
	d.addr[5] = 0x06;
	d.transport = DEVICE_STORE_CLASSIC;
	memcpy(d.name, "Speaker", d.name_len = 7);
	memcpy(d.alias, "Desk \xc3\xa9", d.alias_len = 7);
	strlcpy(d.abilities, "audio", sizeof(d.abilities));
	d.link.have = 1;
	memset(d.link.key, 0x73, sizeof(d.link.key));
	text_seed(dir, "classic", 0, t,
	    device_store_format(&d, t, sizeof(t)));

	d.transport = DEVICE_STORE_BOTH;
	d.last = DEVICE_STORE_LE;
	d.have_hid = 1;
	d.hid_vendor = 0x1234;
	d.hid_product = 0x5678;
	d.hid_version = 0x0100;
	d.ltk.have = 1;
	memset(d.ltk.key, 0x74, sizeof(d.ltk.key));
	d.ltk.size = 7;
	d.ltk.ediv = 0x2468;
	memset(d.ltk.rand, 0x75, sizeof(d.ltk.rand));
	text_seed(dir, "both", 0, t, device_store_format(&d, t, sizeof(t)));

	text_seed(dir, "newer", 0, newer, (int)strlen(newer));

	memset(&a, 0, sizeof(a));
	memcpy(a.name, "Laptop", a.name_len = 6);
	text_seed(dir, "adapter", 1, t,
	    device_store_adapter_format(&a, t, sizeof(t)));
	a.ssp_off = 1;
	text_seed(dir, "adapter_ssp_off", 1, t,
	    device_store_adapter_format(&a, t, sizeof(t)));
}

/*
 * fuzz_store_dir's records: kind, ID, contents, mode, then what the
 * contents take (fuzz_store_dir.c says).  VALID(t) is a valid device
 * file, device t modulo 3 at address (t / 4) modulo 4; a valid adapter
 * file, REC(7, i, 2, m), takes no t.
 */
#define	REC(k, i, c, m)	(k), (i), (c), (m)
#define	VALID(k, i, m, t)	REC(k, i, 2, m), (t)

static void
store_dir_seeds(const char *dir)
{
	/* Three devices, the adapter file, a cache and an SDP record */
	static const uint8_t usable[] = { 0x00,
	    VALID(0, 0, 0, 0), VALID(0, 1, 0, 1), VALID(0, 2, 0, 11),
	    REC(7, 0, 2, 0), REC(5, 0, 2, 0), REC(6, 1, 2, 0) };
	/* Temporary files: device, cache, SDP, adapter, a folder, a link */
	static const uint8_t tmp[] = { 0x00,
	    VALID(1, 0, 0, 0), REC(2, 1, 0, 0), 0x00, 0x03, 'a', 'b', 'c',
	    REC(3, 2, 3, 0), REC(8, 0, 3, 0), REC(10, 1, 0, 0x80),
	    REC(11, 2, 0, 0x80), VALID(0, 3, 0, 1) };
	/* Damaged device and adapter files, one .damaged there already */
	static const uint8_t damaged[] = { 0x00,
	    REC(0, 0, 1, 0), 0x00, 0x01, 0x03, 'b', 'a', 'd',
	    REC(4, 0, 3, 0),
	    REC(7, 0, 1, 0), 0x01, 0x02, 'z', 'z',
	    VALID(0, 1, 0, 2) };
	/* A newer version's file beside a usable one */
	static const uint8_t newer[] = { 0x00,
	    REC(0, 0, 0, 0), 0x00, 0x17,
	    'b', 'l', 'u', 'e', 't', 'o', 'o', 't', 'h', '-', 'd', 'e', 'v',
	    'i', 'c', 'e', ' ', '1', '\n', 'e', 'n', 'd', '\n',
	    VALID(0, 1, 0, 1) };
	/* One address twice, the later time used; then at one time */
	static const uint8_t dup[] = { 0x00,
	    VALID(0, 0, 2, 1), VALID(0, 1, 4, 2),
	    VALID(0, 2, 0, 4), VALID(0, 3, 0, 5) };
	/* Open to others; a folder and a link by a device's name */
	static const uint8_t perms[] = { 0x00,
	    VALID(0, 0, 1, 0), REC(10, 1, 0, 0), REC(11, 2, 0, 0),
	    REC(7, 0, 2, 1), VALID(0, 3, 0, 2) };
	/* Caches: too long, empty, usable; SDP too long */
	static const uint8_t caches[] = { 0x00,
	    VALID(0, 0, 0, 0), VALID(0, 1, 0, 1), VALID(0, 2, 0, 11),
	    REC(5, 0, 4, 0), REC(5, 1, 3, 0), REC(5, 2, 2, 0),
	    REC(6, 2, 4, 0), REC(6, 3, 2, 0) };
	/* Read first as another user */
	static const uint8_t other[] = { 0x01,
	    VALID(0, 0, 0, 0), VALID(1, 1, 0, 1), REC(0, 2, 1, 0), 0x00,
	    0x01, 0x01, 'x', REC(7, 0, 2, 0), REC(5, 0, 3, 0) };
	struct buf b;

#define	SEED(a) do {							\
	b.n = 0;							\
	put(&b, (a), sizeof(a));					\
	save(dir, #a, &b);						\
} while (0)
	SEED(usable);
	SEED(tmp);
	SEED(damaged);
	SEED(newer);
	SEED(dup);
	SEED(perms);
	SEED(caches);
	SEED(other);
#undef SEED
}

/*
 * hcsecd's files (task G12): the configuration shipped with FreeBSD's
 * form, one with keys in both places, and a key file alone.  Invented
 * addresses and keys only.
 */
static void
hcsecd_seeds(const char *dir)
{
	static const char conf[] =
	    "# hcsecd.conf\n"
	    "device {\n\tbdaddr\t00:11:22:33:44:55;\n\tname\t\"Speaker\";\n"
	    "\tkey\tnokey;\n\tpin\t\"0000\";\n}\n"
	    "device {\n\tbdaddr\t00:11:22:33:44:56;\n\tname\t\"Pad\";\n"
	    "\tkey\t0x00112233445566778899aabbccddeeff;\n\tpin\tnopin;\n}\n";
	/* FreeBSD's own hcsecd.conf, its comments left out (K599). */
	static const char shipped[] =
	    "device {\n\tbdaddr\t00:00:00:00:00:00;\n\tname\t\"Default entry\";"
	    "\n\tkey\tnokey;\n\tpin\tnopin;\n}\n"
	    "device {\n\tbdaddr\t00:01:02:03:04:05;\n\tname\t\"Dummy\";\n"
	    "\tkey\tnokey;\n\tpin\t\"0000\";\n}\n"
	    "device {\n\tbdaddr\t00:11:22:33:44:55;\n\tname\t\"Dummy\";\n"
	    "\tkey\t0x00112233445566778899aabbccddeeff;\n\tpin\tnopin;\n}\n";
	static const char keys[] =
	    "00:11:22:33:44:55 0f0e0d0c0b0a09080706050403020100\n"
	    "00:11:22:33:44:57 00000000000000000000000000000000\n";
	static struct buf out;

	out.n = 0;
	put(&out, conf, sizeof(conf) - 1);
	save(dir, "conf", &out);
	put8(&out, 0);
	put(&out, keys, sizeof(keys) - 1);
	save(dir, "conf_keys", &out);
	out.n = 0;
	put8(&out, 0);
	put(&out, keys, sizeof(keys) - 1);
	save(dir, "keys_only", &out);
	out.n = 0;
	put(&out, shipped, sizeof(shipped) - 1);
	save(dir, "shipped", &out);
}

int
main(int argc, char **argv)
{
	static struct buf lists, out;
	char answer[1024], saved[1024], maps[1024], gatt[1024], cdir[1024];
	char smp[1024], le[1024], cl[1024], leh[1024], clh[1024];
	char cli[1024], dfile[1024], sdir[1024], hcs[1024];
	char name[32];
	uint8_t set[5];
	int io, sc;
	struct sdp_hid h;
	size_t all, at, n;
	uint8_t i;

	if (argc != 2)
		errx(2, "usage: mkseeds DIR");
	if ((size_t)snprintf(answer, sizeof(answer), "%s/fuzz_sdp_answer",
	    argv[1]) >= sizeof(answer) ||
	    (size_t)snprintf(saved, sizeof(saved), "%s/fuzz_sdp_saved",
	    argv[1]) >= sizeof(saved) ||
	    (size_t)snprintf(maps, sizeof(maps), "%s/fuzz_hid_map",
	    argv[1]) >= sizeof(maps) ||
	    (size_t)snprintf(gatt, sizeof(gatt), "%s/fuzz_gatt",
	    argv[1]) >= sizeof(gatt) ||
	    (size_t)snprintf(cdir, sizeof(cdir), "%s/fuzz_hogp_cache",
	    argv[1]) >= sizeof(cdir) ||
	    (size_t)snprintf(smp, sizeof(smp), "%s/fuzz_smp",
	    argv[1]) >= sizeof(smp) ||
	    (size_t)snprintf(le, sizeof(le), "%s/fuzz_le_scan",
	    argv[1]) >= sizeof(le) ||
	    (size_t)snprintf(cl, sizeof(cl), "%s/fuzz_classic_scan",
	    argv[1]) >= sizeof(cl) ||
	    (size_t)snprintf(leh, sizeof(leh), "%s/fuzz_le_hci",
	    argv[1]) >= sizeof(leh) ||
	    (size_t)snprintf(clh, sizeof(clh), "%s/fuzz_classic_hci",
	    argv[1]) >= sizeof(clh) ||
	    (size_t)snprintf(cli, sizeof(cli), "%s/fuzz_client",
	    argv[1]) >= sizeof(cli) ||
	    (size_t)snprintf(dfile, sizeof(dfile), "%s/fuzz_device_file",
	    argv[1]) >= sizeof(dfile) ||
	    (size_t)snprintf(sdir, sizeof(sdir), "%s/fuzz_store_dir",
	    argv[1]) >= sizeof(sdir) ||
	    (size_t)snprintf(hcs, sizeof(hcs), "%s/fuzz_hcsecd",
	    argv[1]) >= sizeof(hcs))
		errx(1, "%s: path too long", argv[1]);

	lists.n = 0;
	all = open_(&lists, SDP_DE_SEQ);
	hid_record(&lists);
	close_(&lists, all);

	out.n = 0;
	put8(&out, 1);
	response(&out, lists.b, lists.n, 0);
	save(answer, "one", &out);

	out.n = 0;
	put8(&out, 1);
	for (at = 0, i = 1; at < lists.n; at += n, i++) {
		n = MIN(lists.n - at, 200);
		response(&out, lists.b + at, n, at + n < lists.n ? i : 0);
	}
	save(answer, "continued", &out);

	if (sdp_read_hid(lists.b, lists.n, &h) != 0)
		errx(1, "the HID record is not read");
	out.b[0] = 1;		/* mode: the FNV-1 made right */
	if ((n = sdp_hid_save(&h, out.b + 1, sizeof(out.b) - 1)) == 0)
		errx(1, "the HID record is not saved");
	out.n = 1 + n;
	save(saved, "saved", &out);

	lists.n = 0;
	all = open_(&lists, SDP_DE_SEQ);
	hid_record(&lists);
	pnp_record(&lists);
	close_(&lists, all);
	out.n = 0;
	put8(&out, 1);
	response(&out, lists.b, lists.n, 0);
	save(answer, "with_pnp", &out);

	out.n = 0;
	put8(&out, 1);
	put16(&out, 7);
	put8(&out, SDP_ERROR_RSP);
	put16(&out, 0);
	put16(&out, 2);
	put16(&out, 0x0003);	/* Invalid request syntax, 4.4.1 */
	save(answer, "error", &out);

	map_seed(maps, "mouse", MOUSE, sizeof(MOUSE));
	map_seed(maps, "keyboard", KEYBOARD, sizeof(KEYBOARD));
	map_seed(maps, "gamepad", GAMEPAD, sizeof(GAMEPAD));
	map_seed(maps, "two_ids", TWO_IDS, sizeof(TWO_IDS));
	map_seed(maps, "km_mouse", KM_MOUSE, sizeof(KM_MOUSE));
	map_seed(maps, "k580", K580, sizeof(K580));
	map_seed(maps, "dualsense", ds_desc, sizeof(ds_desc));

	gatt_seeds(gatt, cdir);

	for (io = 0; io < 5; io++)
		for (sc = 0; sc < 2; sc++) {
			memset(set, 0, sizeof(set));
			set[0] = (uint8_t)io;
			set[1] = (uint8_t)sc;
			out.n = 0;
			put(&out, set, sizeof(set));
			(void)snprintf(name, sizeof(name), "io%d_%s", io,
			    sc ? "sc" : "legacy");
			save(smp, name, &out);
		}

	scan_seeds(le, cl);
	hci_seeds(leh, clh);
	client_seeds(cli);
	device_file_seeds(dfile);
	store_dir_seeds(sdir);
	hcsecd_seeds(hcs);
	return (0);
}
