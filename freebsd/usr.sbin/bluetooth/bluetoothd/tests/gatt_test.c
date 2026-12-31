/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The fbsd-ble authors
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
 * Tests for gatt.c.  A simulated device, written here from the server's
 * side of Core v7.0, Vol 3, Part F (ATT), answers the client; its
 * database is shaped like a typical LE mouse's: GAP,
 * GATT, a 128-bit vendor service, HID with a long Report Map, a Report
 * with Client Characteristic Configuration and Report Reference
 * descriptors, and Battery.  Our own GAP Service is tested by sending it
 * requests directly.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <errno.h>
#include <string.h>

#include <atf-c.h>

/*
 * Under ASan, its allocation hooks count what is not freed.  Declared
 * here, as clang's sanitizer/allocator_interface.h gives it, since that
 * header does not pass -Wstrict-prototypes.
 */
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define	COUNT_ALLOCS
int	__sanitizer_install_malloc_and_free_hooks(
	    void (*)(const volatile void *, size_t),
	    void (*)(const volatile void *));
#endif
#endif

#include "gatt.h"
#include "simdev.h"

static const uint8_t vendor_service[16] = {
	0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
	0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10
};
static const uint8_t vendor_char[16] = {
	0x99, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
	0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10
};
static uint8_t report_map[100];
static uint16_t h_hid, h_hid_end, h_report_map, h_report, h_cccd, h_ref;
static uint16_t h_secret, h_battery, h_vendor, h_sc, h_sc_ccc;

static void
mouse_db(void)
{
	struct sattr *svc, *a;
	size_t i;

	simdev_reset();

	svc = simdev_service("\x00\x18", 2);
	simdev_characteristic(GATT_PROP_READ, 0x2a00, NULL, "LE Mouse", 8);
	simdev_characteristic(GATT_PROP_READ, 0x2a01, NULL, "\xc2\x03", 2);
	simdev_end_service(svc);

	svc = simdev_service("\x01\x18", 2);
	h_sc = simdev_characteristic(GATT_PROP_INDICATE, 0x2a05, NULL,
	    "\0\0\0\0", 4)->handle;
	a = simdev_add(GATT_UUID_CCC, "\0\0", 2);
	a->writable = 1;
	h_sc_ccc = a->handle;
	simdev_end_service(svc);

	svc = simdev_service(vendor_service, 16);
	h_vendor = simdev_characteristic(GATT_PROP_READ | GATT_PROP_WRITE, 0,
	    vendor_char, "v", 1)->handle;
	S.db[h_vendor - 1].writable = 1;
	simdev_end_service(svc);

	svc = simdev_service("\x12\x18", 2);
	h_hid = svc->handle;
	for (i = 0; i < sizeof(report_map); i++)
		report_map[i] = i;
	h_report_map = simdev_characteristic(GATT_PROP_READ, 0x2a4b, NULL,
	    report_map, sizeof(report_map))->handle;
	h_report = simdev_characteristic(GATT_PROP_READ | GATT_PROP_NOTIFY,
	    0x2a4d, NULL, "\0\0\0\0", 4)->handle;
	a = simdev_add(GATT_UUID_CCC, "\0\0", 2);
	a->writable = 1;
	h_cccd = a->handle;
	h_ref = simdev_add(0x2908, "\x01\x01", 2)->handle; /* ID 1, Input */
	a = simdev_characteristic(GATT_PROP_READ, 0x2a4a, NULL,
	    "\x01\x01\x00\x03", 4);
	a->read_error = 0x05;		/* Insufficient Authentication */
	h_secret = a->handle;
	simdev_end_service(svc);
	h_hid_end = svc->group_end;

	svc = simdev_service("\x0f\x18", 2);
	h_battery = simdev_characteristic(GATT_PROP_READ | GATT_PROP_NOTIFY,
	    0x2a19, NULL, "\x55", 1)->handle;
	simdev_end_service(svc);
}

static void
cb_value(void *arg __unused, uint16_t handle, const uint8_t *v __unused,
    size_t len, int indication)
{

	if (indication) {
		S.nind++;
		return;
	}
	S.nntf++;
	S.ntf_handle = handle;
	S.ntf_len = len;
}

static const struct gatt_ops ops = { simdev_send, cb_value };

/* Deliver everything in flight until quiet. */
static struct gatt_client *
client(uint16_t rx_mtu)
{
	struct gatt_client *c;

	ATF_REQUIRE((c = gatt_new(&ops, NULL, rx_mtu, "host", 0x0080))
	    != NULL);
	return (c);
}

/* --- Results gathered by the procedure callbacks --- */

static struct {
	int		done, error;
	uint16_t	svc_start[16], svc_end[16];
	struct gatt_uuid svc_uuid[16];
	int		nsvc;
	uint16_t	chr_decl[16], chr_vh[16];
	uint8_t		chr_props[16];
	struct gatt_uuid chr_uuid[16];
	int		nchr;
	uint16_t	desc_h[16];
	struct gatt_uuid desc_uuid[16];
	int		ndesc;
	uint8_t		value[GATT_MAX_VALUE];
	size_t		len;
} R;

static void
on_done(void *arg __unused, int error)
{

	R.done++;
	R.error = error;
}

static void
on_service(void *arg __unused, uint16_t s, uint16_t e,
    const struct gatt_uuid *u)
{

	ATF_REQUIRE(R.nsvc < 16);
	R.svc_start[R.nsvc] = s;
	R.svc_end[R.nsvc] = e;
	R.svc_uuid[R.nsvc] = *u;
	R.nsvc++;
}

static void
on_char(void *arg __unused, uint16_t decl, uint8_t props, uint16_t vh,
    const struct gatt_uuid *u)
{

	ATF_REQUIRE(R.nchr < 16);
	R.chr_decl[R.nchr] = decl;
	R.chr_props[R.nchr] = props;
	R.chr_vh[R.nchr] = vh;
	R.chr_uuid[R.nchr] = *u;
	R.nchr++;
}

static void
on_desc(void *arg __unused, uint16_t h, const struct gatt_uuid *u)
{

	ATF_REQUIRE(R.ndesc < 16);
	R.desc_h[R.ndesc] = h;
	R.desc_uuid[R.ndesc] = *u;
	R.ndesc++;
}

static void
on_read(void *arg __unused, int error, const uint8_t *v, size_t len)
{

	R.done++;
	R.error = error;
	R.len = len;
	if (v != NULL)
		memcpy(R.value, v, len);
}

static void
reset_results(void)
{

	memset(&R, 0, sizeof(R));
}

/* --- Client tests --- */

ATF_TC_WITHOUT_HEAD(uuid);
ATF_TC_BODY(uuid, tc)
{
	struct gatt_uuid u;
	uint16_t v;

	gatt_uuid16(&u, 0x1812);
	/* 00001812-0000-1000-8000-00805F9B34FB, least significant first */
	ATF_CHECK(memcmp(u.b, "\xfb\x34\x9b\x5f\x80\x00\x00\x80"
	    "\x00\x10\x00\x00\x12\x18\x00\x00", 16) == 0);
	ATF_CHECK(gatt_uuid_is16(&u, 0x1812));
	ATF_CHECK(!gatt_uuid_is16(&u, 0x1813));
	memcpy(u.b, vendor_service, 16);
	ATF_CHECK(!gatt_uuid_get16(&u, &v));
}

ATF_TC_WITHOUT_HEAD(discover_services);
ATF_TC_BODY(discover_services, tc)
{
	struct gatt_client *c;

	mouse_db();
	reset_results();
	c = client(23);
	ATF_REQUIRE(gatt_discover_services(c, on_service, on_done, NULL) == 0);
	simdev_run(c);
	ATF_REQUIRE_EQ(1, R.done);
	ATF_CHECK_EQ(0, R.error);
	ATF_REQUIRE_EQ(5, R.nsvc);
	ATF_CHECK(gatt_uuid_is16(&R.svc_uuid[0], 0x1800));
	ATF_CHECK(gatt_uuid_is16(&R.svc_uuid[1], 0x1801));
	ATF_CHECK(memcmp(R.svc_uuid[2].b, vendor_service, 16) == 0);
	ATF_CHECK(gatt_uuid_is16(&R.svc_uuid[3], 0x1812));
	ATF_CHECK_EQ(h_hid, R.svc_start[3]);
	ATF_CHECK_EQ(h_hid_end, R.svc_end[3]);
	ATF_CHECK(gatt_uuid_is16(&R.svc_uuid[4], 0x180f));
	ATF_CHECK_EQ(1, S.max_outstanding);
	gatt_free(c);
}

/* The last service may end at 0xFFFF: no further request (Part G 4.4.1) */
ATF_TC_WITHOUT_HEAD(discover_services_last_ffff);
ATF_TC_BODY(discover_services_last_ffff, tc)
{
	struct gatt_client *c;

	mouse_db();
	reset_results();
	S.db[h_battery - 2 - 1].group_end = 0xffff;	/* Battery service */
	c = client(23);
	ATF_REQUIRE(gatt_discover_services(c, on_service, on_done, NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(5, R.nsvc);
	ATF_CHECK_EQ(0xffff, R.svc_end[4]);
	/*
	 * GAP and GATT; the 128-bit vendor service alone; HID and Battery,
	 * which ends at 0xFFFF: three requests, and no fourth.
	 */
	ATF_CHECK_EQ(3, S.requests);
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(discover_characteristics);
ATF_TC_BODY(discover_characteristics, tc)
{
	struct gatt_client *c;

	mouse_db();
	reset_results();
	c = client(23);
	ATF_REQUIRE(gatt_discover_characteristics(c, h_hid, h_hid_end,
	    on_char, on_done, NULL) == 0);
	simdev_run(c);
	ATF_REQUIRE_EQ(1, R.done);
	ATF_CHECK_EQ(0, R.error);
	ATF_REQUIRE_EQ(3, R.nchr);
	ATF_CHECK(gatt_uuid_is16(&R.chr_uuid[0], 0x2a4b));
	ATF_CHECK_EQ(h_report_map, R.chr_vh[0]);
	ATF_CHECK(gatt_uuid_is16(&R.chr_uuid[1], 0x2a4d));
	ATF_CHECK_EQ(GATT_PROP_READ | GATT_PROP_NOTIFY, R.chr_props[1]);
	ATF_CHECK_EQ(h_report, R.chr_vh[1]);
	ATF_CHECK_EQ(h_secret, R.chr_vh[2]);

	/* A 128-bit characteristic UUID */
	reset_results();
	ATF_REQUIRE(gatt_discover_characteristics(c, h_vendor - 2,
	    h_vendor, on_char, on_done, NULL) == 0);
	simdev_run(c);
	ATF_REQUIRE_EQ(1, R.nchr);
	ATF_CHECK(memcmp(R.chr_uuid[0].b, vendor_char, 16) == 0);
	ATF_CHECK_EQ(h_vendor, R.chr_vh[0]);
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(discover_descriptors);
ATF_TC_BODY(discover_descriptors, tc)
{
	struct gatt_client *c;
	int sent;

	mouse_db();
	reset_results();
	c = client(23);
	/* The Report's descriptors: value handle + 1 to the next decl - 1 */
	ATF_REQUIRE(gatt_discover_descriptors(c, h_report + 1, h_ref,
	    on_desc, on_done, NULL) == 0);
	simdev_run(c);
	ATF_REQUIRE_EQ(1, R.done);
	ATF_CHECK_EQ(0, R.error);
	ATF_REQUIRE_EQ(2, R.ndesc);
	ATF_CHECK_EQ(h_cccd, R.desc_h[0]);
	ATF_CHECK(gatt_uuid_is16(&R.desc_uuid[0], GATT_UUID_CCC));
	ATF_CHECK_EQ(h_ref, R.desc_h[1]);
	ATF_CHECK(gatt_uuid_is16(&R.desc_uuid[1], 0x2908));

	/* No descriptors: done without a request (Part G 4.7.1) */
	reset_results();
	sent = S.nsent;
	ATF_REQUIRE(gatt_discover_descriptors(c, h_report_map + 1,
	    h_report_map, on_desc, on_done, NULL) == 0);
	ATF_CHECK_EQ(1, R.done);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(sent, S.nsent);
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(read_long);
ATF_TC_BODY(read_long, tc)
{
	struct gatt_client *c;

	mouse_db();
	reset_results();
	c = client(23);
	ATF_REQUIRE(gatt_read(c, h_report_map, on_read, NULL) == 0);
	simdev_run(c);
	ATF_REQUIRE_EQ(1, R.done);
	ATF_CHECK_EQ(0, R.error);
	ATF_REQUIRE_EQ(sizeof(report_map), R.len);
	ATF_CHECK(memcmp(R.value, report_map, R.len) == 0);
	/* 100 octets at 22 per part: a Read and four Read Blobs */
	ATF_CHECK_EQ(5, S.requests);

	/* Exactly 22 octets: one empty Read Blob response ends it */
	reset_results();
	S.db[h_report_map - 1].len = 22;
	S.requests = 0;
	ATF_REQUIRE(gatt_read(c, h_report_map, on_read, NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(22, R.len);
	ATF_CHECK_EQ(2, S.requests);

	/* The longest value, 512 octets (Part F 3.2.9) */
	reset_results();
	S.db[h_report_map - 1].len = GATT_MAX_VALUE;
	ATF_REQUIRE(gatt_read(c, h_report_map, on_read, NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(GATT_MAX_VALUE, R.len);

	/* A server that claims more than 512 */
	reset_results();
	S.db[h_report_map - 1].len = GATT_MAX_VALUE + 40;
	ATF_REQUIRE(gatt_read(c, h_report_map, on_read, NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(GATT_ERR_PROTOCOL, R.error);
	gatt_free(c);
}

/* Read Using Characteristic UUID (Part G 4.8.2), for the Database Hash */
static void
cut_pair(uint8_t *pdu, size_t *len)
{
	if (pdu[0] == 0x09)
		*len -= 1;	/* the pair ends past the PDU */
}

static void
short_length(uint8_t *pdu, size_t *len __unused)
{
	if (pdu[0] == 0x09)
		pdu[1] = 1;	/* shorter than a handle */
}

static uint16_t bad_handle;

static void
other_handle(uint8_t *pdu, size_t *len __unused)
{
	if (pdu[0] == 0x09)
		le16enc(&pdu[2], bad_handle);	/* the first pair's */
}

ATF_TC_WITHOUT_HEAD(read_uuid);
ATF_TC_BODY(read_uuid, tc)
{
	static const uint8_t hash[16] = {
		1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
	};
	struct gatt_client *c;
	struct sattr *svc;

	mouse_db();
	svc = simdev_service("\x01\x18", 2);
	simdev_characteristic(GATT_PROP_READ, 0x2b2a, NULL, hash,
	    sizeof(hash));
	simdev_end_service(svc);
	reset_results();
	c = client(23);
	ATF_REQUIRE(gatt_read_uuid(c, 0x0001, 0xffff, 0x2b2a, on_read,
	    NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(1, R.done);
	ATF_CHECK_EQ(0, R.error);
	ATF_REQUIRE_EQ(16, R.len);
	ATF_CHECK(memcmp(R.value, hash, 16) == 0);
	ATF_CHECK_EQ(0x08, S.last[0]);		/* Read By Type */
	ATF_CHECK_EQ(0x2b2a, le16dec(&S.last[5]));
	/* None: Attribute Not Found, for the caller to tell apart */
	reset_results();
	ATF_REQUIRE(gatt_read_uuid(c, 0x0001, 0xffff, 0x2bff, on_read,
	    NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(ATT_ERR_ATTRIBUTE_NOT_FOUND, R.error);
	ATF_CHECK_EQ(0, R.len);
	/* A range the request cannot have */
	ATF_CHECK_EQ(-1, gatt_read_uuid(c, 0, 0xffff, 0x2b2a, on_read, NULL));
	ATF_CHECK_EQ(-1, gatt_read_uuid(c, 9, 8, 0x2b2a, on_read, NULL));
	/* Responses that do not hold together */
	S.corrupt = cut_pair;
	reset_results();
	ATF_REQUIRE(gatt_read_uuid(c, 0x0001, 0xffff, 0x2b2a, on_read,
	    NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(GATT_ERR_PROTOCOL, R.error);
	S.corrupt = short_length;
	reset_results();
	ATF_REQUIRE(gatt_read_uuid(c, 0x0001, 0xffff, 0x2b2a, on_read,
	    NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(GATT_ERR_PROTOCOL, R.error);
	/* A handle outside the range asked for (K361 item 7) */
	S.corrupt = other_handle;
	bad_handle = 0x0000;
	reset_results();
	ATF_REQUIRE(gatt_read_uuid(c, 0x0001, 0x00ff, 0x2b2a, on_read,
	    NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(GATT_ERR_PROTOCOL, R.error);
	bad_handle = 0x0100;
	reset_results();
	ATF_REQUIRE(gatt_read_uuid(c, 0x0001, 0x00ff, 0x2b2a, on_read,
	    NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(GATT_ERR_PROTOCOL, R.error);
	bad_handle = 0x00ff;			/* the last in range: kept */
	reset_results();
	ATF_REQUIRE(gatt_read_uuid(c, 0x0001, 0x00ff, 0x2b2a, on_read,
	    NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(16, R.len);
	S.corrupt = NULL;
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(read_errors);
ATF_TC_BODY(read_errors, tc)
{
	struct gatt_client *c;

	mouse_db();
	reset_results();
	c = client(23);
	ATF_REQUIRE(gatt_read(c, h_secret, on_read, NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(1, R.done);
	ATF_CHECK_EQ(0x05, R.error);	/* Insufficient Authentication */
	ATF_CHECK_EQ(0, R.len);

	reset_results();
	ATF_REQUIRE(gatt_read(c, 0x0fff, on_read, NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(0x01, R.error);	/* Invalid Handle */

	/* The bearer is still usable after errors (Part F 3.4.1.1) */
	reset_results();
	ATF_REQUIRE(gatt_read(c, h_battery, on_read, NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(1, R.len);
	ATF_CHECK_EQ(0x55, R.value[0]);
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(mtu_exchange);
ATF_TC_BODY(mtu_exchange, tc)
{
	struct gatt_client *c;

	/* The smaller of the two Rx MTUs */
	mouse_db();
	reset_results();
	S.mtu = 100;
	c = client(64);
	ATF_REQUIRE(gatt_exchange_mtu(c, on_done, NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(64, gatt_mtu(c));
	ATF_CHECK_EQ(64, S.att_mtu);
	/* Only once per connection */
	ATF_CHECK(gatt_exchange_mtu(c, on_done, NULL) == -1);

	/* Long reads now use 63-octet parts */
	reset_results();
	S.requests = 0;
	ATF_REQUIRE(gatt_read(c, h_report_map, on_read, NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(sizeof(report_map), R.len);
	ATF_CHECK(memcmp(R.value, report_map, R.len) == 0);
	ATF_CHECK_EQ(2, S.requests);
	gatt_free(c);

	/* A server that does not support it: the default stays */
	mouse_db();
	reset_results();
	S.mtu = 0;
	c = client(64);
	ATF_REQUIRE(gatt_exchange_mtu(c, on_done, NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(1, R.done);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(GATT_DEFAULT_MTU, gatt_mtu(c));
	gatt_free(c);

	/* An invalid server MTU below the default changes nothing */
	mouse_db();
	reset_results();
	S.mtu = 20;
	c = client(64);
	ATF_REQUIRE(gatt_exchange_mtu(c, on_done, NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(GATT_DEFAULT_MTU, gatt_mtu(c));
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(write_cccd);
ATF_TC_BODY(write_cccd, tc)
{
	struct gatt_client *c;
	uint8_t v[2];

	mouse_db();
	reset_results();
	c = client(23);
	le16enc(v, GATT_CCC_NOTIFY);
	ATF_REQUIRE(gatt_write(c, h_cccd, v, 2, on_done, NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(1, R.done);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(2, S.db[h_cccd - 1].len);
	ATF_CHECK_EQ(GATT_CCC_NOTIFY, le16dec(S.db[h_cccd - 1].value));

	/* A read-only attribute */
	reset_results();
	ATF_REQUIRE(gatt_write(c, h_battery, v, 2, on_done, NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(0x03, R.error);	/* Write Not Permitted */

	/* Too long for the MTU */
	ATF_CHECK(gatt_write(c, h_cccd, report_map, 21, on_done, NULL)
	    == -1);

	/* Write Without Response */
	ATF_REQUIRE(gatt_write_cmd(c, h_vendor, (const uint8_t *)"abc", 3)
	    == 0);
	simdev_run(c);
	ATF_CHECK_EQ(3, S.db[h_vendor - 1].len);
	ATF_CHECK(memcmp(S.db[h_vendor - 1].value, "abc", 3) == 0);
	gatt_free(c);
}

/* gatt_forget(): dropped, nothing written, and wanted afresh later */
ATF_TC_WITHOUT_HEAD(forget);
ATF_TC_BODY(forget, tc)
{
	struct gatt_client *c;
	struct gatt_sub *s;

	mouse_db();
	reset_results();
	c = client(23);
	ATF_REQUIRE((s = gatt_subscribe(c, h_report, h_cccd, GATT_CCC_NOTIFY,
	    cb_value, NULL, on_done, NULL)) != NULL);
	simdev_run(c);
	ATF_CHECK_EQ(GATT_CCC_NOTIFY, le16dec(S.db[h_cccd - 1].value));
	S.requests = 0;
	gatt_forget(c, s);
	simdev_run(c);
	ATF_CHECK_EQ(0, S.requests);
	ATF_CHECK_EQ(GATT_CCC_NOTIFY, le16dec(S.db[h_cccd - 1].value));
	gatt_forget(c, NULL);
	/* Subscribed again, it is written again: nothing is assumed */
	le16enc(S.db[h_cccd - 1].value, 0);
	ATF_REQUIRE((s = gatt_subscribe(c, h_report, h_cccd, GATT_CCC_NOTIFY,
	    cb_value, NULL, on_done, NULL)) != NULL);
	simdev_run(c);
	ATF_CHECK_EQ(1, S.requests);
	ATF_CHECK_EQ(GATT_CCC_NOTIFY, le16dec(S.db[h_cccd - 1].value));
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(notifications);
ATF_TC_BODY(notifications, tc)
{
	struct gatt_client *c;
	uint8_t p[8];

	mouse_db();
	c = client(23);
	p[0] = 0x1b;
	le16enc(&p[1], h_report);
	memcpy(&p[3], "\x01\x02\x03\x04\x05", 5);
	gatt_input(c, p, 8);
	ATF_CHECK_EQ(1, S.nntf);
	ATF_CHECK_EQ(h_report, S.ntf_handle);
	ATF_CHECK_EQ(5, S.ntf_len);
	ATF_CHECK_EQ(0, S.nsent);	/* nothing answers a notification */

	/* Handle 0 is invalid: ignored (Part F 3.4.7.1) */
	le16enc(&p[1], 0);
	gatt_input(c, p, 8);
	ATF_CHECK_EQ(1, S.nntf);

	/* Indications are confirmed, valid or not (Part F 3.4.7.2) */
	p[0] = 0x1d;
	le16enc(&p[1], 7);
	gatt_input(c, p, 7);
	ATF_CHECK_EQ(1, S.nind);
	ATF_CHECK_EQ(1, S.last_len);
	ATF_CHECK_EQ(0x1e, S.last[0]);
	le16enc(&p[1], 0);
	gatt_input(c, p, 3);
	ATF_CHECK_EQ(1, S.nind);
	ATF_CHECK_EQ(2, S.nsent);
	gatt_free(c);
}

/* Several procedures at once go one request at a time. */
static int chained;

static void
on_done_chain(void *arg, int error)
{
	struct gatt_client *c = arg;

	ATF_CHECK_EQ(0, error);
	chained++;
	/* start another procedure from a callback */
	if (chained == 1)
		ATF_CHECK(gatt_read(c, h_battery, on_read, NULL) == 0);
}

ATF_TC_WITHOUT_HEAD(queueing);
ATF_TC_BODY(queueing, tc)
{
	struct gatt_client *c;

	mouse_db();
	reset_results();
	chained = 0;
	c = client(23);
	ATF_REQUIRE(gatt_discover_services(c, on_service, on_done_chain, c)
	    == 0);
	ATF_REQUIRE(gatt_discover_characteristics(c, 1, 0xffff, on_char,
	    on_done_chain, c) == 0);
	ATF_REQUIRE(gatt_read(c, h_report_map, on_read, NULL) == 0);
	ATF_CHECK_EQ(1, S.outstanding);
	simdev_run(c);
	ATF_CHECK_EQ(2, chained);
	ATF_CHECK_EQ(5, R.nsvc);
	ATF_CHECK(R.nchr >= 8);
	ATF_CHECK_EQ(2, R.done);	/* the Report Map and the battery */
	ATF_CHECK_EQ(1, R.len);		/* the battery came last */
	ATF_CHECK_EQ(1, S.max_outstanding);
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(timeout);
ATF_TC_BODY(timeout, tc)
{
	struct gatt_client *c;
	time_t d;
	int sent;

	mouse_db();
	reset_results();
	S.silent = 1;
	c = client(23);
	ATF_CHECK_EQ(0, gatt_deadline(c));
	ATF_REQUIRE(gatt_read(c, h_battery, on_read, NULL) == 0);
	ATF_REQUIRE(gatt_discover_services(c, on_service, on_done, NULL) == 0);
	simdev_run(c);
	d = gatt_deadline(c);
	ATF_CHECK(d != 0);
	ATF_CHECK_EQ(0, R.done);
	gatt_timeout(c);
	/* Both procedures fail; the bearer is dead (Part F 3.3.3) */
	ATF_CHECK_EQ(2, R.done);
	ATF_CHECK_EQ(GATT_ERR_TIMEOUT, R.error);
	ATF_CHECK(gatt_dead(c));
	ATF_CHECK_EQ(0, gatt_deadline(c));
	sent = S.nsent;
	ATF_CHECK(gatt_read(c, h_battery, on_read, NULL) == -1);
	ATF_CHECK(gatt_write_cmd(c, h_vendor, (const uint8_t *)"a", 1) == -1);
	/* Not even indications are confirmed now */
	gatt_input(c, (const uint8_t *)"\x1d\x07\x00", 3);
	ATF_CHECK_EQ(sent, S.nsent);
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(send_failure);
ATF_TC_BODY(send_failure, tc)
{
	struct gatt_client *c;

	mouse_db();
	reset_results();
	S.send_fails = 1;
	c = client(23);
	ATF_REQUIRE(gatt_read(c, h_battery, on_read, NULL) == 0);
	ATF_CHECK_EQ(1, R.done);
	ATF_CHECK_EQ(GATT_ERR_CLOSED, R.error);
	ATF_CHECK(gatt_dead(c));
	gatt_free(c);
}

/* Corrupted responses */
static void
bad_length_field(uint8_t *p, size_t *n __unused)
{

	if (p[0] == 0x11)
		p[1] = 5;		/* not 6 or 20 */
}

static void
backwards_handles(uint8_t *p, size_t *n)
{

	if (p[0] == 0x11 && *n >= 14)
		le16enc(&p[8], 1);	/* second service before the first */
}

static void
wrong_opcode(uint8_t *p, size_t *n __unused)
{

	if (p[0] == 0x0b)
		p[0] = 0x0d;
}

static void
out_of_range(uint8_t *p, size_t *n __unused)
{

	if (p[0] == 0x09)
		le16enc(&p[2], 0x0fff);	/* beyond the requested range */
}

/* Only the opcode: too short to hold the Length field */
static void
opcode_only(uint8_t *p, size_t *n)
{

	if (p[0] == 0x11 || p[0] == 0x09)
		*n = 1;
}

/*
 * A list whose last entry is one octet short (task E7): Find Information
 * (0x05), Read By Type (0x09) and Read By Group Type (0x11) Responses,
 * Part F, 3.4.3.2, 3.4.4.2 and 3.4.4.10.
 */
static void
last_entry_cut(uint8_t *p, size_t *n)
{

	if ((p[0] == 0x05 || p[0] == 0x09 || p[0] == 0x11) && *n > 2)
		(*n)--;
}

static void
check_protocol_error(corrupt_fn *fn, int what)
{
	struct gatt_client *c;

	mouse_db();
	reset_results();
	S.corrupt = fn;
	c = client(23);
	if (what == 0)
		ATF_REQUIRE(gatt_discover_services(c, on_service, on_done,
		    NULL) == 0);
	else if (what == 1)
		ATF_REQUIRE(gatt_read(c, h_battery, on_read, NULL) == 0);
	else if (what == 2)
		ATF_REQUIRE(gatt_discover_characteristics(c, h_hid,
		    h_hid_end, on_char, on_done, NULL) == 0);
	else
		ATF_REQUIRE(gatt_discover_descriptors(c, h_report + 1, h_ref,
		    on_desc, on_done, NULL) == 0);
	simdev_run(c);
	ATF_CHECK_EQ(1, R.done);
	ATF_CHECK_EQ(GATT_ERR_PROTOCOL, R.error);
	ATF_CHECK(!gatt_dead(c));
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(bad_responses);
ATF_TC_BODY(bad_responses, tc)
{

	check_protocol_error(bad_length_field, 0);
	check_protocol_error(backwards_handles, 0);
	check_protocol_error(wrong_opcode, 1);
	check_protocol_error(out_of_range, 2);
	check_protocol_error(opcode_only, 0);
	check_protocol_error(opcode_only, 2);
	check_protocol_error(last_entry_cut, 0);
	check_protocol_error(last_entry_cut, 2);
	check_protocol_error(last_entry_cut, 3);
}

ATF_TC_WITHOUT_HEAD(unexpected_response);
ATF_TC_BODY(unexpected_response, tc)
{
	struct gatt_client *c;

	mouse_db();
	reset_results();
	c = client(23);
	/* A response with nothing asked is ignored */
	gatt_input(c, (const uint8_t *)"\x0b\x55", 2);
	ATF_CHECK_EQ(0, S.nsent);
	ATF_CHECK(!gatt_dead(c));
	gatt_free(c);
}


/* --- Subscriptions --- */

struct rcv {
	int		n, nind;
	uint16_t	handle;
	size_t		len;
};

static void
on_value(void *arg, uint16_t handle, const uint8_t *v __unused, size_t len,
    int indication)
{
	struct rcv *r = arg;

	r->n++;
	r->nind += indication;
	r->handle = handle;
	r->len = len;
}

static void
notify(struct gatt_client *c, uint8_t op, uint16_t handle, const void *v,
    size_t len)
{
	uint8_t p[32];

	p[0] = op;
	le16enc(&p[1], handle);
	memcpy(&p[3], v, len);
	gatt_input(c, p, 3 + len);
}

static uint16_t
ccc_value(uint16_t h)
{

	return (le16dec(S.db[h - 1].value));
}

/*
 * Two receivers of one handle each get its values; the CCC is turned on
 * for the first and off after the last, and written only then.
 */
ATF_TC_WITHOUT_HEAD(subscribe_two);
ATF_TC_BODY(subscribe_two, tc)
{
	struct gatt_client *c;
	struct gatt_sub *a, *b;
	struct rcv ra, rb;

	mouse_db();
	reset_results();
	memset(&ra, 0, sizeof(ra));
	memset(&rb, 0, sizeof(rb));
	c = client(23);
	a = gatt_subscribe(c, h_report, h_cccd, GATT_CCC_NOTIFY, on_value,
	    &ra, on_done, NULL);
	ATF_REQUIRE(a != NULL);
	simdev_run(c);
	ATF_CHECK_EQ(1, R.done);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(GATT_CCC_NOTIFY, ccc_value(h_cccd));
	ATF_CHECK_EQ(1, S.requests);

	b = gatt_subscribe(c, h_report, h_cccd, GATT_CCC_NOTIFY, on_value,
	    &rb, on_done, NULL);
	ATF_REQUIRE(b != NULL);
	ATF_CHECK_EQ(2, R.done);		/* nothing to write */
	ATF_CHECK_EQ(1, S.requests);

	notify(c, 0x1b, h_report, "\x01\x02\x03", 3);
	ATF_CHECK_EQ(1, ra.n);
	ATF_CHECK_EQ(1, rb.n);
	ATF_CHECK_EQ(h_report, rb.handle);
	ATF_CHECK_EQ(3, rb.len);
	ATF_CHECK_EQ(1, S.nntf);		/* the general receiver too */
	notify(c, 0x1b, h_battery, "\x50", 1);	/* not theirs */
	ATF_CHECK_EQ(1, ra.n);
	ATF_CHECK_EQ(1, rb.n);

	gatt_unsubscribe(c, a);
	simdev_run(c);
	ATF_CHECK_EQ(1, S.requests);		/* b still wants it */
	notify(c, 0x1b, h_report, "\x01", 1);
	ATF_CHECK_EQ(1, ra.n);
	ATF_CHECK_EQ(2, rb.n);

	gatt_unsubscribe(c, b);
	simdev_run(c);
	ATF_CHECK_EQ(2, S.requests);		/* the last one: off */
	ATF_CHECK_EQ(0, ccc_value(h_cccd));
	notify(c, 0x1b, h_report, "\x01", 1);
	ATF_CHECK_EQ(2, rb.n);
	gatt_free(c);
}

/* Subscribing and unsubscribing from inside a delivery. */
static struct gatt_client *dc;
static struct gatt_sub *ds[4];
static struct rcv dr[4];

static void
on_value_meddle(void *arg __unused, uint16_t handle, const uint8_t *v,
    size_t len, int indication)
{

	on_value(&dr[0], handle, v, len, indication);
	if (dr[0].n > 1)
		return;
	gatt_unsubscribe(dc, ds[1]);
	gatt_unsubscribe(dc, ds[0]);
	ds[3] = gatt_subscribe(dc, h_report, 0, 0, on_value, &dr[3], NULL,
	    NULL);
	ATF_CHECK(ds[3] != NULL);
}

ATF_TC_WITHOUT_HEAD(subscribe_during_delivery);
ATF_TC_BODY(subscribe_during_delivery, tc)
{

	mouse_db();
	memset(dr, 0, sizeof(dr));
	dc = client(23);
	ds[0] = gatt_subscribe(dc, h_report, 0, 0, on_value_meddle, NULL,
	    NULL, NULL);
	ds[1] = gatt_subscribe(dc, h_report, 0, 0, on_value, &dr[1], NULL,
	    NULL);
	ds[2] = gatt_subscribe(dc, h_report, 0, 0, on_value, &dr[2], NULL,
	    NULL);
	ATF_REQUIRE(ds[0] != NULL && ds[1] != NULL && ds[2] != NULL);
	ATF_CHECK_EQ(0, S.requests);		/* no CCC: nothing written */

	notify(dc, 0x1b, h_report, "\x01", 1);
	ATF_CHECK_EQ(1, dr[0].n);
	ATF_CHECK_EQ(0, dr[1].n);		/* removed before its turn */
	ATF_CHECK_EQ(1, dr[2].n);
	ATF_CHECK_EQ(0, dr[3].n);		/* added during it */

	notify(dc, 0x1b, h_report, "\x01", 1);
	ATF_CHECK_EQ(1, dr[0].n);
	ATF_CHECK_EQ(0, dr[1].n);
	ATF_CHECK_EQ(2, dr[2].n);
	ATF_CHECK_EQ(1, dr[3].n);
	gatt_unsubscribe(dc, ds[2]);
	gatt_unsubscribe(dc, ds[3]);
	gatt_free(dc);
}

/* An indication reaches every receiver and is confirmed once. */
ATF_TC_WITHOUT_HEAD(subscribe_indication);
ATF_TC_BODY(subscribe_indication, tc)
{
	struct gatt_client *c;
	struct rcv ra, rb;

	mouse_db();
	memset(&ra, 0, sizeof(ra));
	memset(&rb, 0, sizeof(rb));
	c = client(23);
	ATF_REQUIRE(gatt_subscribe(c, h_report, 0, 0, on_value, &ra, NULL,
	    NULL) != NULL);
	ATF_REQUIRE(gatt_subscribe(c, h_report, 0, 0, on_value, &rb, NULL,
	    NULL) != NULL);
	notify(c, 0x1d, h_report, "\x07", 1);
	ATF_CHECK_EQ(1, ra.nind);
	ATF_CHECK_EQ(1, rb.nind);
	ATF_CHECK_EQ(1, S.nsent);
	ATF_CHECK_EQ(0x1e, S.last[0]);
	gatt_free(c);
}

/* Errors, and a refused CCC write that is tried again next time. */
ATF_TC_WITHOUT_HEAD(subscribe_errors);
ATF_TC_BODY(subscribe_errors, tc)
{
	struct gatt_client *c;
	struct rcv r;

	mouse_db();
	reset_results();
	c = client(23);
	errno = 0;
	ATF_CHECK(gatt_subscribe(c, 0, 0, 0, on_value, &r, NULL, NULL) ==
	    NULL);
	ATF_CHECK_EQ(EINVAL, errno);
	ATF_CHECK(gatt_subscribe(c, h_report, 0, 0, NULL, &r, NULL, NULL) ==
	    NULL);
	ATF_CHECK(gatt_subscribe(c, h_report, h_cccd, 0, on_value, &r, NULL,
	    NULL) == NULL);
	ATF_CHECK(gatt_subscribe(c, h_report, h_cccd, 0x0004, on_value, &r,
	    NULL, NULL) == NULL);
	ATF_REQUIRE(gatt_subscribe(c, h_report, h_cccd, GATT_CCC_NOTIFY,
	    on_value, &r, NULL, NULL) != NULL);
	errno = 0;
	ATF_CHECK(gatt_subscribe(c, h_report, h_ref, GATT_CCC_NOTIFY,
	    on_value, &r, NULL, NULL) == NULL);	/* another CCC handle */
	ATF_CHECK_EQ(EINVAL, errno);
	simdev_run(c);

	/* The battery level is read-only: the device refuses the write. */
	reset_results();
	ATF_REQUIRE(gatt_subscribe(c, h_battery, h_battery, GATT_CCC_NOTIFY,
	    on_value, &r, on_done, NULL) != NULL);
	simdev_run(c);
	ATF_CHECK_EQ(1, R.done);
	ATF_CHECK_EQ(0x03, R.error);		/* Write Not Permitted */
	S.requests = 0;
	ATF_REQUIRE(gatt_subscribe(c, h_battery, h_battery, GATT_CCC_NOTIFY,
	    on_value, &r, on_done, NULL) != NULL);
	simdev_run(c);
	ATF_CHECK_EQ(1, S.requests);		/* tried again */
	ATF_CHECK_EQ(2, R.done);

	/* A dead bearer takes no subscriptions. */
	S.silent = 1;
	ATF_REQUIRE(gatt_read(c, h_battery, on_read, NULL) == 0);
	gatt_timeout(c);
	errno = 0;
	ATF_CHECK(gatt_subscribe(c, h_report, 0, 0, on_value, &r, NULL,
	    NULL) == NULL);
	ATF_CHECK_EQ(EPIPE, errno);
	gatt_free(c);
}

/* At most GATT_MAX_QUEUED procedures wait; each counts once. */
ATF_TC_WITHOUT_HEAD(queue_limit);
ATF_TC_BODY(queue_limit, tc)
{
	struct gatt_client *c;
	int i;

	mouse_db();
	reset_results();
	c = client(23);
	ATF_REQUIRE(gatt_discover_services(c, on_service, on_done, NULL) ==
	    0);
	for (i = 1; i < GATT_MAX_QUEUED; i++)
		ATF_REQUIRE(gatt_read(c, h_battery, on_read, NULL) == 0);
	errno = 0;
	ATF_CHECK(gatt_read(c, h_battery, on_read, NULL) == -1);
	ATF_CHECK_EQ(EBUSY, errno);
	ATF_CHECK(gatt_write(c, h_cccd, (const uint8_t *)"\0\0", 2, on_done,
	    NULL) == -1);
	ATF_CHECK_EQ(1, S.nsent);		/* nothing more was sent */
	simdev_run(c);
	ATF_CHECK_EQ(GATT_MAX_QUEUED, R.done);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(5, R.nsvc);		/* the discovery went on */
	ATF_CHECK(gatt_read(c, h_battery, on_read, NULL) == 0);
	gatt_free(c);
}

/* Service Changed (Part G 7.1): indications on, valid ranges reported. */
static int nchanged;
static uint16_t changed_start, changed_end;

static void
on_changed(void *arg __unused, uint16_t start, uint16_t end)
{

	nchanged++;
	changed_start = start;
	changed_end = end;
}

ATF_TC_WITHOUT_HEAD(service_changed);
ATF_TC_BODY(service_changed, tc)
{
	struct gatt_client *c;
	struct gatt_sub *w;
	int sent;

	mouse_db();
	reset_results();
	nchanged = 0;
	c = client(23);
	w = gatt_watch_changed(c, h_sc, h_sc_ccc, on_changed, NULL, on_done,
	    NULL);
	ATF_REQUIRE(w != NULL);
	simdev_run(c);
	ATF_CHECK_EQ(1, R.done);
	ATF_CHECK_EQ(GATT_CCC_INDICATE, ccc_value(h_sc_ccc));

	sent = S.nsent;
	notify(c, 0x1d, h_sc, "\x10\x00\x20\x00", 4);
	ATF_CHECK_EQ(1, nchanged);
	ATF_CHECK_EQ(0x0010, changed_start);
	ATF_CHECK_EQ(0x0020, changed_end);
	ATF_CHECK_EQ(sent + 1, S.nsent);	/* confirmed */

	/* Broken values are confirmed but not reported. */
	notify(c, 0x1d, h_sc, "\x10\x00\x20", 3);	/* too short */
	notify(c, 0x1d, h_sc, "\x00\x00\x20\x00", 4);	/* start 0 */
	notify(c, 0x1d, h_sc, "\x20\x00\x10\x00", 4);	/* start > end */
	notify(c, 0x1b, h_sc, "\x10\x00\x20\x00", 4);	/* not indicated */
	ATF_CHECK_EQ(1, nchanged);
	ATF_CHECK_EQ(sent + 4, S.nsent);

	gatt_unsubscribe(c, w);
	simdev_run(c);
	ATF_CHECK_EQ(0, ccc_value(h_sc_ccc));
	gatt_free(c);
}

/* --- Our GAP Service (Vol 3, Part C, Section 12) --- */

static struct gatt_client *
server(const char *name)
{
	struct gatt_client *c;

	memset(&S, 0, sizeof(S));
	ATF_REQUIRE((c = gatt_new(&ops, NULL, 64, name, 0x0080)) != NULL);
	return (c);
}

static void
request(struct gatt_client *c, const char *pdu, size_t n)
{

	S.nsent = 0;
	S.last_len = 0;
	gatt_input(c, (const uint8_t *)pdu, n);
}

static void
check_error(uint8_t req, uint16_t handle, uint8_t code)
{

	ATF_REQUIRE_EQ(1, S.nsent);
	ATF_REQUIRE_EQ(5, S.last_len);
	ATF_CHECK_EQ(0x01, S.last[0]);
	ATF_CHECK_EQ(req, S.last[1]);
	ATF_CHECK_EQ(handle, le16dec(&S.last[2]));
	ATF_CHECK_EQ(code, S.last[4]);
}

ATF_TC_WITHOUT_HEAD(gap_server);
ATF_TC_BODY(gap_server, tc)
{
	struct gatt_client *c;

	c = server("FreeBSD host");

	/* Find Information over everything: five 16-bit types */
	request(c, "\x04\x01\x00\xff\xff", 5);
	ATF_REQUIRE_EQ(2 + 5 * 4, S.last_len);
	ATF_CHECK(memcmp(S.last, "\x05\x01"
	    "\x01\x00\x00\x28" "\x02\x00\x03\x28" "\x03\x00\x00\x2a"
	    "\x04\x00\x03\x28" "\x05\x00\x01\x2a", 22) == 0);

	/* Primary services: GAP, handles 1-5 */
	request(c, "\x10\x01\x00\xff\xff\x00\x28", 7);
	ATF_REQUIRE_EQ(8, S.last_len);
	ATF_CHECK(memcmp(S.last, "\x11\x06\x01\x00\x05\x00\x00\x18", 8)
	    == 0);
	request(c, "\x10\x06\x00\xff\xff\x00\x28", 7);
	check_error(0x10, 6, 0x0a);	/* Attribute Not Found */

	/* Characteristics, as Read By Type: two declarations */
	request(c, "\x08\x01\x00\x05\x00\x03\x28", 7);
	ATF_REQUIRE_EQ(2 + 2 * 7, S.last_len);
	ATF_CHECK(memcmp(S.last, "\x09\x07"
	    "\x02\x00\x02\x03\x00\x00\x2a"
	    "\x04\x00\x02\x05\x00\x01\x2a", 16) == 0);

	/* The same type given as a 128-bit UUID */
	request(c, "\x08\x01\x00\x05\x00"
	    "\xfb\x34\x9b\x5f\x80\x00\x00\x80\x00\x10\x00\x00\x03\x28\x00\x00",
	    21);
	ATF_CHECK_EQ(16, S.last_len);

	/* Device Name, then Appearance */
	request(c, "\x0a\x03\x00", 3);
	ATF_REQUIRE_EQ(1 + 12, S.last_len);
	ATF_CHECK(memcmp(S.last, "\x0b" "FreeBSD host", 13) == 0);
	request(c, "\x0a\x05\x00", 3);
	ATF_CHECK(S.last_len == 3 && memcmp(S.last, "\x0b\x80\x00", 3) == 0);

	/* Find By Type Value: where is the GAP Service? */
	request(c, "\x06\x01\x00\xff\xff\x00\x28\x00\x18", 9);
	ATF_CHECK(S.last_len == 5 &&
	    memcmp(S.last, "\x07\x01\x00\x05\x00", 5) == 0);

	/* Errors (Part F 3.4) */
	request(c, "\x0a\x09\x00", 3);
	check_error(0x0a, 9, 0x01);	/* Invalid Handle */
	request(c, "\x04\x05\x00\x01\x00", 5);
	check_error(0x04, 5, 0x01);	/* start > end */
	request(c, "\x0a\x03", 2);
	check_error(0x0a, 0, 0x04);	/* Invalid PDU */
	request(c, "\x10\x01\x00\xff\xff\x03\x28", 7);
	check_error(0x10, 1, 0x10);	/* Unsupported Group Type */
	request(c, "\x12\x03\x00\x41", 4);
	check_error(0x12, 0, 0x06);	/* Write: Request Not Supported */
	request(c, "\x0c\x03\x00\x20\x00", 5);
	check_error(0x0c, 3, 0x07);	/* Invalid Offset */

	/* Commands we do not support are ignored */
	request(c, "\x52\x03\x00\x41", 4);
	ATF_CHECK_EQ(0, S.nsent);
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(gap_server_long_name);
ATF_TC_BODY(gap_server_long_name, tc)
{
	struct gatt_client *c;
	char name[300];

	memset(name, 'n', sizeof(name) - 1);
	name[sizeof(name) - 1] = '\0';
	c = server(name);
	/* At most 248 octets (Part C 12.1); 22 per part at the default */
	request(c, "\x0a\x03\x00", 3);
	ATF_CHECK_EQ(23, S.last_len);
	request(c, "\x0c\x03\x00\xf0\x00", 5);	/* offset 240 */
	ATF_CHECK_EQ(1 + 8, S.last_len);
	request(c, "\x0c\x03\x00\xf8\x00", 5);	/* offset 248: empty */
	ATF_CHECK_EQ(1, S.last_len);
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(gap_server_mtu);
ATF_TC_BODY(gap_server_mtu, tc)
{
	struct gatt_client *c;

	c = server("h");
	/* The device asks: we answer with our Rx MTU, then use the minimum */
	request(c, "\x02\x30\x00", 3);
	ATF_CHECK(S.last_len == 3 && memcmp(S.last, "\x03\x40\x00", 3) == 0);
	ATF_CHECK_EQ(0x30, gatt_mtu(c));
	gatt_free(c);
}

#ifdef COUNT_ALLOCS
static long live_allocs;

static void
count_malloc(const volatile void *p __unused, size_t n __unused)
{

	live_allocs++;
}

static void
count_free(const volatile void *p __unused)
{

	live_allocs--;
}
#endif

/*
 * A CCC write still queued when the client is freed: its own record is
 * freed too (K530).  Counted only under ASan, through its allocation
 * hooks; elsewhere the free is only run.
 */
ATF_TC_WITHOUT_HEAD(free_pending_ccc);
ATF_TC_BODY(free_pending_ccc, tc)
{
	struct gatt_client *c;
	long before;

	mouse_db();
	reset_results();
	S.silent = 1;		/* the write is never answered */
#ifdef COUNT_ALLOCS
	ATF_REQUIRE(__sanitizer_install_malloc_and_free_hooks(count_malloc,
	    count_free) != 0);
#endif
	before = 0;
#ifdef COUNT_ALLOCS
	before = live_allocs;
#endif
	c = client(23);
	ATF_REQUIRE(gatt_subscribe(c, h_report, h_cccd, GATT_CCC_NOTIFY,
	    cb_value, NULL, on_done, NULL) != NULL);
	simdev_run(c);
	ATF_CHECK_EQ(1, S.requests);
	gatt_free(c);
#ifdef COUNT_ALLOCS
	ATF_CHECK_EQ_MSG(before, live_allocs, "%ld allocations not freed",
	    live_allocs - before);
#else
	(void)before;
#endif
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, uuid);
	ATF_TP_ADD_TC(tp, discover_services);
	ATF_TP_ADD_TC(tp, discover_services_last_ffff);
	ATF_TP_ADD_TC(tp, discover_characteristics);
	ATF_TP_ADD_TC(tp, discover_descriptors);
	ATF_TP_ADD_TC(tp, read_long);
	ATF_TP_ADD_TC(tp, read_errors);
	ATF_TP_ADD_TC(tp, read_uuid);
	ATF_TP_ADD_TC(tp, forget);
	ATF_TP_ADD_TC(tp, mtu_exchange);
	ATF_TP_ADD_TC(tp, write_cccd);
	ATF_TP_ADD_TC(tp, notifications);
	ATF_TP_ADD_TC(tp, queueing);
	ATF_TP_ADD_TC(tp, timeout);
	ATF_TP_ADD_TC(tp, send_failure);
	ATF_TP_ADD_TC(tp, bad_responses);
	ATF_TP_ADD_TC(tp, unexpected_response);
	ATF_TP_ADD_TC(tp, gap_server);
	ATF_TP_ADD_TC(tp, gap_server_long_name);
	ATF_TP_ADD_TC(tp, gap_server_mtu);
	ATF_TP_ADD_TC(tp, subscribe_two);
	ATF_TP_ADD_TC(tp, subscribe_during_delivery);
	ATF_TP_ADD_TC(tp, subscribe_indication);
	ATF_TP_ADD_TC(tp, subscribe_errors);
	ATF_TP_ADD_TC(tp, queue_limit);
	ATF_TP_ADD_TC(tp, service_changed);

	ATF_TP_ADD_TC(tp, free_pending_ccc);
	return (atf_no_error());
}
