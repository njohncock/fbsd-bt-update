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
 * Tests for hogp.c against the simulated device of simdev.c, with a
 * database laid out like a typical LE mouse's (simmouse.c).
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <stdlib.h>
#include <string.h>

#include <atf-c.h>

#include "gatt.h"
#include "hogp.h"
#include "simdev.h"
#include "simmouse.h"

static struct gatt_client	*gc;
static struct hogp		*hp;

static struct {
	int		ready, error;
	uint8_t		packet[600];
	size_t		len;
	int		npackets;
	int		index;		/* the last report's service */
	int		nbattery, battery;	/* task F6a */
	int		requests_at_ready;	/* task S1 */
	int		nbattery_at_ready;
} R;

static const struct gatt_ops gops = { simdev_send, NULL };

static void
on_ready(void *arg __unused, int error)
{

	R.ready++;
	R.error = error;
	if (R.ready == 1) {		/* the first setup's */
		R.requests_at_ready = S.requests;
		R.nbattery_at_ready = R.nbattery;
	}
}

static void
on_input(void *arg __unused, int index, const uint8_t *p, size_t len)
{

	R.npackets++;
	R.index = index;
	memcpy(R.packet, p, len);
	R.len = len;
}

static void
on_battery(void *arg __unused, int level)
{

	R.nbattery++;
	R.battery = level;
}

static const struct hogp_ops hops = { on_ready, on_input, on_battery };

static void
setup(void)
{

	memset(&R, 0, sizeof(R));
	R.index = -1;
	ATF_REQUIRE((gc = gatt_new(&gops, NULL, 23, "host", 0)) != NULL);
	ATF_REQUIRE((hp = hogp_new(gc, &hops, NULL)) != NULL);
	ATF_REQUIRE(hogp_start(hp) == 0);
	simdev_run(gc);
}

static void
teardown(void)
{

	hogp_free(hp);
	gatt_free(gc);
}

static void
notify(uint16_t handle, const char *v, size_t len)
{
	uint8_t p[64];

	p[0] = 0x1b;
	le16enc(&p[1], handle);
	memcpy(&p[3], v, len);
	gatt_input(gc, p, 3 + len);
}

ATF_TC_WITHOUT_HEAD(setup_mouse);
ATF_TC_BODY(setup_mouse, tc)
{
	const struct hogp_info *info;
	const struct hogp_service *svc;
	int i;

	simmouse();
	setup();
	ATF_REQUIRE_EQ(1, R.ready);
	ATF_CHECK_EQ_MSG(0, R.error, "error %d, phase %s", R.error, hogp_phase(hp));
	info = hogp_info(hp);
	ATF_CHECK_EQ(1, info->nservices);
	ATF_CHECK(info->have_battery);
	ATF_REQUIRE((svc = hogp_service(hp, 0)) != NULL);
	ATF_CHECK(hogp_service(hp, 1) == NULL);
	ATF_CHECK(hogp_service(hp, -1) == NULL);
	ATF_CHECK(svc->usable);
	ATF_CHECK_EQ(4, svc->ninput);
	ATF_CHECK_EQ(1, svc->noutput);
	ATF_CHECK(info->have_pnp);
	ATF_CHECK_EQ(0x02, info->vendor_id_source);
	ATF_CHECK_EQ(0x1235, info->vendor_id);
	ATF_CHECK_EQ(0xaa22, info->product_id);
	ATF_CHECK_EQ(0x0001, info->version);
	ATF_CHECK_EQ(0x0101, svc->bcd_hid);
	ATF_CHECK_EQ(HOGP_FLAG_REMOTE_WAKE | HOGP_FLAG_NORMALLY_CONNECTABLE,
	    svc->flags);
	ATF_CHECK(svc->report_map != NULL);
	/* HOGP 4.8: notifications on every Input Report */
	for (i = 0; i < 4; i++)
		ATF_CHECK_EQ(GATT_CCC_NOTIFY,
		    le16dec(S.db[h_cccd[i] - 1].value));
	ATF_CHECK_EQ(1, S.max_outstanding);
	teardown();
}

ATF_TC_WITHOUT_HEAD(input_packets);
ATF_TC_BODY(input_packets, tc)
{

	simmouse();
	setup();
	ATF_REQUIRE_EQ(0, R.error);

	/* The mouse report, ID 1: 1, report, from service 0 */
	notify(h_report[1], "\x01\x02\x00\x03\x00\x00\x00", 7);
	ATF_REQUIRE_EQ(1, R.npackets);
	ATF_CHECK_EQ(0, R.index);
	ATF_REQUIRE_EQ(8, R.len);
	ATF_CHECK(memcmp(R.packet, "\x01\x01\x02\x00\x03\x00\x00\x00",
	    8) == 0);

	/* The keyboard report, ID 2, at another handle */
	notify(h_report[0], "\x00\x00\x04\x00", 4);
	ATF_CHECK_EQ(2, R.npackets);
	ATF_CHECK(R.len == 5 && R.packet[0] == 2);

	/* Boot reports and other handles are ignored (HOGP 4.14) */
	notify(h_boot, "\x01\x02\x03", 3);
	notify(h_report[4], "\x07", 1);		/* an output report */
	notify(0x0009, "\x01", 1);
	ATF_CHECK_EQ(2, R.npackets);
	teardown();
}

ATF_TC_WITHOUT_HEAD(output_report);
ATF_TC_BODY(output_report, tc)
{

	simmouse();
	setup();
	ATF_REQUIRE_EQ(0, R.error);
	/* LEDs to Report ID 2: the ID is removed (HOGP 4.8.1) */
	ATF_CHECK(hogp_output(hp, 0, (const uint8_t *)"\x02\x05", 2) == 0);
	simdev_run(gc);
	ATF_CHECK_EQ(1, S.db[h_report[4] - 1].len);
	ATF_CHECK_EQ(0x05, S.db[h_report[4] - 1].value[0]);
	ATF_CHECK_EQ(0x52, S.last[0]);		/* Write Without Response */
	/* No output report with that ID, no such service, nothing at all */
	ATF_CHECK(hogp_output(hp, 0, (const uint8_t *)"\x07\x05", 2) == -1);
	ATF_CHECK(hogp_output(hp, 1, (const uint8_t *)"\x02\x05", 2) == -1);
	ATF_CHECK(hogp_output(hp, -1, (const uint8_t *)"\x02\x05", 2) == -1);
	ATF_CHECK(hogp_output(hp, 0, (const uint8_t *)"", 0) == -1);
	teardown();
}

/* A device without Report IDs: Report ID 0 everywhere */
ATF_TC_WITHOUT_HEAD(no_report_ids);
ATF_TC_BODY(no_report_ids, tc)
{
	struct sattr *svc;

	simdev_reset();
	svc = simdev_service("\x12\x18", 2);
	simmouse_report(0, GATT_PROP_READ | GATT_PROP_NOTIFY, 0,
	    HOGP_REPORT_INPUT);
	simmouse_report(1, GATT_PROP_READ | GATT_PROP_WRITE, 0,
	    HOGP_REPORT_OUTPUT);
	S.db[h_report[1] - 1].writable = 1;
	simdev_characteristic(GATT_PROP_READ, 0x2a4b, NULL, "\x05\x01", 2);
	simdev_characteristic(GATT_PROP_READ, 0x2a4a, NULL, "\x11\x01\x00\x00",
	    4);
	simdev_end_service(svc);
	setup();
	ATF_REQUIRE_EQ(0, R.error);
	ATF_CHECK(!hogp_info(hp)->have_pnp);
	ATF_CHECK(!hogp_info(hp)->have_battery);
	ATF_CHECK_EQ(0, R.nbattery);		/* task F6a */

	notify(h_report[0], "\x09\x08", 2);
	ATF_REQUIRE_EQ(2, R.len);
	ATF_CHECK(memcmp(R.packet, "\x09\x08", 2) == 0);

	/* Output without an ID, by Write Request (no write-no-rsp) */
	ATF_CHECK(hogp_output(hp, 0, (const uint8_t *)"\x03", 1) == 0);
	simdev_run(gc);
	ATF_CHECK_EQ(0x03, S.db[h_report[1] - 1].value[0]);
	teardown();
}

ATF_TC_WITHOUT_HEAD(read_report_map);
ATF_TC_BODY(read_report_map, tc)
{
	const struct hogp_service *svc;

	simmouse();
	setup();
	ATF_REQUIRE_EQ(0, R.error);
	ATF_REQUIRE((svc = hogp_service(hp, 0)) != NULL);
	ATF_REQUIRE(svc->report_map != NULL);
	ATF_REQUIRE_EQ(sizeof(map), svc->report_map_len);
	ATF_CHECK(memcmp(svc->report_map, map, sizeof(map)) == 0);
	teardown();
}

ATF_TC_WITHOUT_HEAD(no_hid_service);
ATF_TC_BODY(no_hid_service, tc)
{
	struct sattr *svc;

	simdev_reset();
	svc = simdev_service("\x0f\x18", 2);
	simdev_characteristic(GATT_PROP_READ, 0x2a19, NULL, "\x55", 1);
	simdev_end_service(svc);
	setup();
	ATF_CHECK_EQ(1, R.ready);
	ATF_CHECK_EQ(HOGP_ERR_NO_HID_SERVICE, R.error);
	teardown();
}

/* A Report without a usable Report Reference is left out */
ATF_TC_WITHOUT_HEAD(bad_report_reference);
ATF_TC_BODY(bad_report_reference, tc)
{

	simmouse();
	S.db[h_ref[2] - 1].read_error = 0x02;	/* Read Not Permitted */
	S.db[h_ref[3] - 1].value[1] = 0x00;	/* Report Type 0: prohibited */
	setup();
	ATF_REQUIRE_EQ(0, R.error);
	ATF_CHECK_EQ(2, hogp_service(hp, 0)->ninput);
	ATF_CHECK_EQ(0, le16dec(S.db[h_cccd[2] - 1].value));
	ATF_CHECK_EQ(0, le16dec(S.db[h_cccd[3] - 1].value));
	notify(h_report[2], "\x01", 1);
	ATF_CHECK_EQ(0, R.npackets);
	teardown();

	/* With no Input Report left there is nothing to use */
	simdev_reset();
	{
		struct sattr *svc = simdev_service("\x12\x18", 2);

		simmouse_report(0, GATT_PROP_READ | GATT_PROP_NOTIFY, 1,
		    HOGP_REPORT_INPUT);
		simdev_end_service(svc);
	}
	S.db[h_ref[0] - 1].read_error = 0x02;
	setup();
	ATF_CHECK_EQ(HOGP_ERR_NO_REPORTS, R.error);
	teardown();
}

ATF_TC_WITHOUT_HEAD(cccd_write_refused);
ATF_TC_BODY(cccd_write_refused, tc)
{

	simmouse();
	S.db[h_cccd[1] - 1].writable = 0;
	setup();
	ATF_CHECK_EQ(1, R.ready);
	ATF_CHECK_EQ(0x03, R.error);		/* Write Not Permitted */
	teardown();
}

/*
 * Two HID Services laid out alike, so their Report IDs repeat: each is
 * used, and each report goes to and from its own service.
 */
ATF_TC_WITHOUT_HEAD(two_hid_services);
ATF_TC_BODY(two_hid_services, tc)
{
	uint16_t in0, out0, cccd0;
	int i;

	simdev_reset();
	simmouse_hid_service(0);
	in0 = h_report[1];
	out0 = h_report[4];
	cccd0 = h_cccd[1];
	simmouse_hid_service(0);
	setup();
	ATF_REQUIRE_EQ(0, R.error);
	ATF_CHECK_EQ(2, hogp_info(hp)->nservices);
	for (i = 0; i < 2; i++) {
		ATF_REQUIRE(hogp_service(hp, i) != NULL);
		ATF_CHECK(hogp_service(hp, i)->usable);
		ATF_CHECK_EQ(4, hogp_service(hp, i)->ninput);
		ATF_CHECK_EQ(1, hogp_service(hp, i)->noutput);
	}
	ATF_CHECK(hogp_service(hp, 2) == NULL);
	ATF_CHECK_EQ(GATT_CCC_NOTIFY, le16dec(S.db[cccd0 - 1].value));
	ATF_CHECK_EQ(GATT_CCC_NOTIFY, le16dec(S.db[h_cccd[1] - 1].value));

	/* Report ID 1 from each service */
	notify(h_report[1], "\x07", 1);
	ATF_REQUIRE_EQ(1, R.npackets);
	ATF_CHECK_EQ(1, R.index);
	ATF_CHECK(R.len == 2 && R.packet[0] == 1 && R.packet[1] == 7);
	notify(in0, "\x08", 1);
	ATF_REQUIRE_EQ(2, R.npackets);
	ATF_CHECK_EQ(0, R.index);
	ATF_CHECK(R.len == 2 && R.packet[0] == 1 && R.packet[1] == 8);

	/* Output Report ID 2 to each service */
	ATF_CHECK(hogp_output(hp, 1, (const uint8_t *)"\x02\x05", 2) == 0);
	simdev_run(gc);
	ATF_CHECK_EQ(0x05, S.db[h_report[4] - 1].value[0]);
	ATF_CHECK_EQ(0x00, S.db[out0 - 1].value[0]);
	ATF_CHECK(hogp_output(hp, 0, (const uint8_t *)"\x02\x06", 2) == 0);
	simdev_run(gc);
	ATF_CHECK_EQ(0x06, S.db[out0 - 1].value[0]);
	ATF_CHECK_EQ(0x05, S.db[h_report[4] - 1].value[0]);
	teardown();
}

/* Each service's own Report Map */
ATF_TC_WITHOUT_HEAD(report_map_per_service);
ATF_TC_BODY(report_map_per_service, tc)
{
	const struct hogp_service *s0, *s1;
	uint16_t map0;

	simdev_reset();
	simmouse_hid_service(0);
	map0 = h_map;
	simmouse_hid_service(0);
	S.db[map0 - 1].len = 10;	/* shorter, and different */
	S.db[map0 - 1].value[0] = 0xff;
	setup();
	ATF_REQUIRE_EQ(0, R.error);
	ATF_REQUIRE((s0 = hogp_service(hp, 0)) != NULL);
	ATF_REQUIRE((s1 = hogp_service(hp, 1)) != NULL);
	ATF_REQUIRE_EQ(10, s0->report_map_len);
	ATF_CHECK_EQ(0xff, s0->report_map[0]);
	ATF_CHECK(memcmp(s0->report_map + 1, map + 1, 9) == 0);
	ATF_REQUIRE_EQ(sizeof(map), s1->report_map_len);
	ATF_CHECK(memcmp(s1->report_map, map, sizeof(map)) == 0);
	teardown();
}

/*
 * A service that cannot be used is left out and keeps its index; the
 * others work.  Without a usable one, setup fails.
 */
ATF_TC_WITHOUT_HEAD(unusable_service_skipped);
ATF_TC_BODY(unusable_service_skipped, tc)
{
	uint16_t in0, cccd0, refs0[4];
	int i;

	/* The first service's Report Map cannot be read */
	simdev_reset();
	simmouse_hid_service(0);
	S.db[h_map - 1].read_error = 0x02;	/* Read Not Permitted */
	in0 = h_report[1];
	cccd0 = h_cccd[1];
	simmouse_hid_service(0);
	setup();
	ATF_REQUIRE_EQ(0, R.error);
	ATF_CHECK(!hogp_service(hp, 0)->usable);
	ATF_CHECK_EQ(0, hogp_service(hp, 0)->ninput);
	ATF_CHECK(hogp_service(hp, 0)->report_map == NULL);
	ATF_CHECK(hogp_service(hp, 1)->usable);
	ATF_CHECK_EQ(0, le16dec(S.db[cccd0 - 1].value));
	notify(in0, "\x01", 1);
	ATF_CHECK_EQ(0, R.npackets);
	notify(h_report[1], "\x01", 1);
	ATF_CHECK_EQ(1, R.npackets);
	ATF_CHECK_EQ(1, R.index);
	ATF_CHECK(hogp_output(hp, 0, (const uint8_t *)"\x02\x05", 2) == -1);
	teardown();

	/* The first service has no usable Input Report */
	simdev_reset();
	simmouse_hid_service(0);
	for (i = 0; i < 4; i++)
		refs0[i] = h_ref[i];
	simmouse_hid_service(0);
	for (i = 0; i < 4; i++)
		S.db[refs0[i] - 1].read_error = 0x02;
	setup();
	ATF_REQUIRE_EQ(0, R.error);
	ATF_CHECK(!hogp_service(hp, 0)->usable);
	ATF_CHECK(hogp_service(hp, 1)->usable);
	teardown();

	/* Neither service can be used */
	simdev_reset();
	simmouse_hid_service(0);
	S.db[h_map - 1].read_error = 0x02;
	simmouse_hid_service(0);
	S.db[h_map - 1].read_error = 0x02;
	setup();
	ATF_CHECK_EQ(1, R.ready);
	ATF_CHECK_EQ(HOGP_ERR_NO_REPORTS, R.error);
	teardown();
}

/* hogp_free() turns the notifications off again */
ATF_TC_WITHOUT_HEAD(free_turns_off);
ATF_TC_BODY(free_turns_off, tc)
{
	int i;

	simmouse();
	setup();
	ATF_REQUIRE_EQ(0, R.error);
	hogp_free(hp);
	hp = NULL;
	simdev_run(gc);
	for (i = 0; i < 4; i++)
		ATF_CHECK_EQ(0, le16dec(S.db[h_cccd[i] - 1].value));
	gatt_free(gc);
}

ATF_TC_WITHOUT_HEAD(timeout_during_setup);
ATF_TC_BODY(timeout_during_setup, tc)
{

	simmouse();
	S.silent = 1;
	setup();
	ATF_CHECK_EQ(0, R.ready);
	gatt_timeout(gc);
	ATF_CHECK_EQ(1, R.ready);
	ATF_CHECK_EQ(GATT_ERR_TIMEOUT, R.error);
	teardown();
}

ATF_TC_WITHOUT_HEAD(send_failure_at_start);
ATF_TC_BODY(send_failure_at_start, tc)
{

	simmouse();
	S.send_fails = 1;
	setup();
	ATF_CHECK_EQ(1, R.ready);
	ATF_CHECK_EQ(GATT_ERR_CLOSED, R.error);
	teardown();
}

/* --- The cache (task F4b, D147) --- */

static uint8_t	cache[HOGP_CACHE_MAX];
static size_t	cache_len;

/*
 * The connection ends with the device answering what hogp_free() sent,
 * so that no answer reaches the next connection.
 */
static void
end_conn(void)
{
	hogp_free(hp);
	simdev_run(gc);
	gatt_free(gc);
}

/* The Service Changed value's handle (Part G 7.1). */
static uint16_t
sc_handle(void)
{
	int i;

	for (i = 0; i < S.n; i++)
		if (S.db[i].type == 0x2a05)
			return (S.db[i].handle);
	return (0);
}

/* The mouse, with a Database Hash in a second GATT service. */
static void
mouse_with_hash(uint8_t fill)
{
	struct sattr *svc;
	uint8_t hash[16];

	simmouse();
	memset(hash, fill, sizeof(hash));
	svc = simdev_service("\x01\x18", 2);
	simdev_characteristic(GATT_PROP_READ, 0x2b2a, NULL, hash,
	    sizeof(hash));
	simdev_end_service(svc);
}

static void
set_hash(uint8_t fill)
{
	int i;

	for (i = 0; i < S.n; i++)
		if (S.db[i].type == 0x2b2a)
			memset(S.db[i].value, fill, 16);
}

/* Discovered, then its cache kept, the connection ended. */
static void
discover_and_keep(void)
{
	setup();
	ATF_REQUIRE_EQ(0, R.error);
	ATF_REQUIRE(hogp_discovered(hp));
	cache_len = hogp_cache(hp, cache, sizeof(cache));
	ATF_REQUIRE(cache_len > 0);
	end_conn();
}

/* A new connection, started from the cache. */
static int
start_cached(void)
{
	memset(&R, 0, sizeof(R));
	R.index = -1;
	S.requests = 0;
	ATF_REQUIRE((gc = gatt_new(&gops, NULL, 23, "host", 0)) != NULL);
	ATF_REQUIRE((hp = hogp_new(gc, &hops, NULL)) != NULL);
	return (hogp_start_cached(hp, cache, cache_len));
}

static void
indicate(uint16_t handle, const char *v, size_t len)
{
	uint8_t p[64];

	p[0] = 0x1d;
	le16enc(&p[1], handle);
	memcpy(&p[3], v, len);
	gatt_input(gc, p, 3 + len);
}

ATF_TC_WITHOUT_HEAD(cache_used);
ATF_TC_BODY(cache_used, tc)
{
	const struct hogp_service *svc;
	const struct hogp_info *info;
	int i;

	simmouse();
	discover_and_keep();
	for (i = 0; i < 4; i++)		/* as hogp_free() leaves them */
		le16enc(S.db[h_cccd[i] - 1].value, 0);
	ATF_REQUIRE_EQ(0, start_cached());
	simdev_run(gc);
	ATF_REQUIRE_EQ(1, R.ready);
	ATF_CHECK_EQ_MSG(0, R.error, "error %d, phase %s", R.error, hogp_phase(hp));
	ATF_CHECK(!hogp_discovered(hp));
	ATF_CHECK_EQ(0, hogp_cache(hp, cache, sizeof(cache)));
	/*
	 * Only the writes, 4 Input Reports and Service Changed, and the
	 * battery: its read, refused, and its CCC write (task F6a).
	 */
	ATF_CHECK_EQ(7, S.requests);
	/* Ready once the 4 Input Reports are written (task S1) */
	ATF_CHECK_EQ(4, R.requests_at_ready);
	for (i = 0; i < 4; i++)
		ATF_CHECK_EQ(GATT_CCC_NOTIFY,
		    le16dec(S.db[h_cccd[i] - 1].value));
	info = hogp_info(hp);
	ATF_CHECK_EQ(1, info->nservices);
	ATF_CHECK(info->have_battery);
	ATF_CHECK(info->have_pnp);
	ATF_CHECK_EQ(0x1235, info->vendor_id);
	ATF_CHECK_EQ(0xaa22, info->product_id);
	ATF_REQUIRE((svc = hogp_service(hp, 0)) != NULL);
	ATF_CHECK(svc->usable);
	ATF_CHECK_EQ(4, svc->ninput);
	ATF_CHECK_EQ(1, svc->noutput);
	ATF_CHECK_EQ(0x0101, svc->bcd_hid);
	ATF_REQUIRE_EQ(sizeof(map), svc->report_map_len);
	ATF_CHECK(memcmp(svc->report_map, map, sizeof(map)) == 0);
	/* Reports come as from a discovered device */
	notify(h_report[1], "\x01\x02\x00\x03\x00\x00\x00", 7);
	ATF_REQUIRE_EQ(1, R.npackets);
	ATF_CHECK(memcmp(R.packet, "\x01\x01\x02\x00\x03\x00\x00\x00",
	    8) == 0);
	end_conn();
}

ATF_TC_WITHOUT_HEAD(cache_hash);
ATF_TC_BODY(cache_hash, tc)
{

	mouse_with_hash(0x11);
	discover_and_keep();
	/* The same hash: one read by UUID, then the writes */
	ATF_REQUIRE_EQ(0, start_cached());
	simdev_run(gc);
	ATF_CHECK_EQ(1, R.ready);
	ATF_CHECK_EQ_MSG(0, R.error, "error %d, phase %s", R.error, hogp_phase(hp));
	ATF_CHECK(!hogp_discovered(hp));
	ATF_CHECK_EQ(8, S.requests);		/* with the battery's two */
	ATF_CHECK_EQ(5, R.requests_at_ready);	/* the hash and 4 (S1) */
	end_conn();
	/* Another hash: discovered instead, once ready */
	set_hash(0x22);
	ATF_REQUIRE_EQ(0, start_cached());
	simdev_run(gc);
	ATF_CHECK_EQ(1, R.ready);
	ATF_CHECK_EQ_MSG(0, R.error, "error %d, phase %s", R.error, hogp_phase(hp));
	ATF_CHECK(hogp_discovered(hp));
	ATF_CHECK(S.requests > 20);
	cache_len = hogp_cache(hp, cache, sizeof(cache));
	ATF_CHECK(cache_len > 0);
	end_conn();
	/* The new cache holds the new hash */
	ATF_REQUIRE_EQ(0, start_cached());
	simdev_run(gc);
	ATF_CHECK(!hogp_discovered(hp));
	end_conn();
}

ATF_TC_WITHOUT_HEAD(service_changed);
ATF_TC_BODY(service_changed, tc)
{
	uint16_t h_sc;

	simmouse();
	setup();
	ATF_REQUIRE_EQ(1, R.ready);
	ATF_REQUIRE((h_sc = sc_handle()) != 0);
	ATF_CHECK_EQ(GATT_CCC_INDICATE, le16dec(S.db[h_sc].value));
	/* Part G 2.5.2: found again, and ready again */
	S.requests = 0;
	indicate(h_sc, "\x01\x00\xff\xff", 4);
	simdev_run(gc);
	ATF_CHECK_EQ(2, R.ready);
	ATF_CHECK_EQ_MSG(0, R.error, "error %d, phase %s", R.error, hogp_phase(hp));
	ATF_CHECK(hogp_discovered(hp));
	ATF_CHECK(S.requests > 20);
	notify(h_report[1], "\x01\x02\x00\x03\x00\x00\x00", 7);
	ATF_CHECK_EQ(1, R.npackets);
	/* A range that cannot be is not one (gatt.c) */
	indicate(h_sc, "\x05\x00\x01\x00", 4);
	simdev_run(gc);
	ATF_CHECK_EQ(2, R.ready);
	end_conn();
	/* During a setup from the cache: discovered instead */
	simmouse();
	discover_and_keep();
	ATF_REQUIRE_EQ(0, start_cached());
	indicate(sc_handle(), "\x01\x00\xff\xff", 4);
	simdev_run(gc);
	ATF_CHECK_EQ(1, R.ready);
	ATF_CHECK_EQ_MSG(0, R.error, "error %d, phase %s", R.error, hogp_phase(hp));
	ATF_CHECK(hogp_discovered(hp));
	end_conn();
}

static int	verified, verify_changed;

static void
on_verified(void *arg __unused, int changed)
{
	verified++;
	verify_changed = changed;
}

/* store.md section 5: the Report Map and References read again */
ATF_TC_WITHOUT_HEAD(cache_verify);
ATF_TC_BODY(cache_verify, tc)
{
	const struct hogp_service *svc;

	simmouse();
	discover_and_keep();
	/* Not after a discovery */
	setup();
	ATF_CHECK_EQ(-1, hogp_verify(hp, on_verified, NULL));
	end_conn();
	/* The same: nothing changes */
	ATF_REQUIRE_EQ(0, start_cached());
	simdev_run(gc);
	ATF_REQUIRE_EQ(1, R.ready);
	verified = 0;
	S.requests = 0;
	ATF_REQUIRE_EQ(0, hogp_verify(hp, on_verified, NULL));
	ATF_CHECK_EQ(-1, hogp_verify(hp, on_verified, NULL));	/* running */
	simdev_run(gc);
	ATF_CHECK_EQ(1, verified);
	ATF_CHECK_EQ(0, verify_changed);
	ATF_CHECK_EQ(1, R.ready);
	ATF_CHECK(S.requests >= 6);	/* the map in parts, 5 references */
	end_conn();
	/* Another Report Map: discovered again, and ready again */
	S.db[h_map - 1].value[10] ^= 0xff;
	ATF_REQUIRE_EQ(0, start_cached());
	simdev_run(gc);
	ATF_REQUIRE_EQ(1, R.ready);
	verified = 0;
	ATF_REQUIRE_EQ(0, hogp_verify(hp, on_verified, NULL));
	simdev_run(gc);
	ATF_CHECK_EQ(1, verified);
	ATF_CHECK_EQ(1, verify_changed);
	ATF_CHECK_EQ(2, R.ready);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK(hogp_discovered(hp));
	ATF_REQUIRE((svc = hogp_service(hp, 0)) != NULL);
	ATF_CHECK(memcmp(svc->report_map, S.db[h_map - 1].value,
	    svc->report_map_len) == 0);
	cache_len = hogp_cache(hp, cache, sizeof(cache));
	ATF_CHECK(cache_len > 0);
	end_conn();
	/* Another Report ID */
	S.db[h_ref[1] - 1].value[0] = 9;
	ATF_REQUIRE_EQ(0, start_cached());
	simdev_run(gc);
	verified = 0;
	ATF_REQUIRE_EQ(0, hogp_verify(hp, on_verified, NULL));
	simdev_run(gc);
	ATF_CHECK_EQ(1, verify_changed);
	ATF_CHECK_EQ(2, R.ready);
	end_conn();
}

/* Anything that is not a whole cache is refused, and nothing is left. */
ATF_TC_WITHOUT_HEAD(cache_damaged);
ATF_TC_BODY(cache_damaged, tc)
{
	uint8_t good[HOGP_CACHE_MAX];
	size_t len, i;
	int round;

	simmouse();
	discover_and_keep();
	memcpy(good, cache, cache_len);
	len = cache_len;
	ATF_REQUIRE((gc = gatt_new(&gops, NULL, 23, "host", 0)) != NULL);
	for (i = 0; i < len; i++) {
		ATF_REQUIRE((hp = hogp_new(gc, &hops, NULL)) != NULL);
		ATF_CHECK_EQ_MSG(-1, hogp_start_cached(hp, good, i),
		    "cut to %zu", i);
		hogp_free(hp);
		memcpy(cache, good, len);
		cache[i] ^= 0x40;
		ATF_REQUIRE((hp = hogp_new(gc, &hops, NULL)) != NULL);
		ATF_CHECK_EQ_MSG(-1, hogp_start_cached(hp, cache, len),
		    "byte %zu", i);
		hogp_free(hp);
	}
	srandom(7);
	for (round = 0; round < 2000; round++) {
		for (i = 0; i < len; i++)
			cache[i] = (uint8_t)random();
		if (round % 2 == 0)
			memcpy(cache, "BTHC\x02", 5);
		ATF_REQUIRE((hp = hogp_new(gc, &hops, NULL)) != NULL);
		ATF_CHECK_EQ(-1, hogp_start_cached(hp, cache,
		    (size_t)random() % (len + 1)));
		hogp_free(hp);
	}
	/* Refused, it can still be discovered */
	ATF_REQUIRE((hp = hogp_new(gc, &hops, NULL)) != NULL);
	ATF_CHECK_EQ(-1, hogp_start_cached(hp, good, len - 1));
	memset(&R, 0, sizeof(R));
	ATF_REQUIRE_EQ(0, hogp_start(hp));
	simdev_run(gc);
	ATF_CHECK_EQ(1, R.ready);
	ATF_CHECK_EQ_MSG(0, R.error, "error %d, phase %s", R.error, hogp_phase(hp));
	end_conn();
	/* Not before setup ends, nor into too small a buffer */
	simmouse();
	ATF_REQUIRE((gc = gatt_new(&gops, NULL, 23, "host", 0)) != NULL);
	ATF_REQUIRE((hp = hogp_new(gc, &hops, NULL)) != NULL);
	ATF_CHECK_EQ(0, hogp_cache(hp, cache, sizeof(cache)));
	ATF_REQUIRE_EQ(0, hogp_start(hp));
	simdev_run(gc);
	ATF_CHECK_EQ(0, hogp_cache(hp, cache, len - 1));
	ATF_CHECK_EQ(len, hogp_cache(hp, cache, len));
	end_conn();
}

/* --- The Battery Level (task F6a, D167) --- */

/* The simulated mouse's Battery Level value, and its CCC after it. */
static uint16_t
battery_handle(void)
{
	uint16_t h;

	for (h = 1; simdev_find(h) != NULL; h++)
		if (simdev_find(h)->type == 0x2a19)
			return (h);
	return (0);
}

ATF_TC_WITHOUT_HEAD(battery_read);
ATF_TC_BODY(battery_read, tc)
{
	uint16_t bh;

	simmouse();
	ATF_REQUIRE((bh = battery_handle()) != 0);
	simdev_find(bh)->read_error = 0;	/* GSS 3.30: 0x55, 85 % */
	setup();
	ATF_REQUIRE_EQ(1, R.ready);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(0, R.nbattery_at_ready);	/* read after ready (S1) */
	ATF_CHECK_EQ(1, R.nbattery);
	ATF_CHECK_EQ(85, R.battery);
	/* BAS 3.1.1: notifications turned on, and followed */
	ATF_CHECK_EQ(GATT_CCC_NOTIFY, le16dec(simdev_find(bh + 1)->value));
	notify(bh, "\x40", 1);
	ATF_CHECK_EQ(2, R.nbattery);
	ATF_CHECK_EQ(64, R.battery);
	notify(bh, "\x00", 1);
	ATF_CHECK_EQ(3, R.nbattery);
	ATF_CHECK_EQ(0, R.battery);
	notify(bh, "\x64", 1);			/* 100, the most */
	ATF_CHECK_EQ(4, R.nbattery);
	ATF_CHECK_EQ(100, R.battery);
	/* Reserved values and other lengths: ignored */
	notify(bh, "\x65", 1);
	notify(bh, "\xff", 1);
	notify(bh, "\x40\x00", 2);
	notify(bh, "", 0);
	ATF_CHECK_EQ(4, R.nbattery);
	ATF_CHECK_EQ(100, R.battery);
	end_conn();
	/* hogp_free() turned them off at the device */
	ATF_CHECK_EQ(0, le16dec(simdev_find(bh + 1)->value));
}

/* A refused read does not fail setup; notifications still come. */
ATF_TC_WITHOUT_HEAD(battery_read_refused);
ATF_TC_BODY(battery_read_refused, tc)
{
	uint16_t bh;

	simmouse();				/* refuses with 0x0a */
	ATF_REQUIRE((bh = battery_handle()) != 0);
	setup();
	ATF_REQUIRE_EQ(1, R.ready);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(0, R.nbattery);
	notify(bh, "\x2a", 1);
	ATF_CHECK_EQ(1, R.nbattery);
	ATF_CHECK_EQ(42, R.battery);
	teardown();
}

/* A value read over 100, or a Battery Level that cannot notify. */
ATF_TC_WITHOUT_HEAD(battery_odd);
ATF_TC_BODY(battery_odd, tc)
{
	uint16_t bh;
	uint8_t decl;

	simmouse();
	ATF_REQUIRE((bh = battery_handle()) != 0);
	simdev_find(bh)->read_error = 0;
	simdev_find(bh)->value[0] = 0x65;	/* 101, reserved */
	setup();
	ATF_REQUIRE_EQ(1, R.ready);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(0, R.nbattery);
	teardown();
	/* Read only: read, nothing written to its CCC */
	simmouse();
	ATF_REQUIRE((bh = battery_handle()) != 0);
	simdev_find(bh)->read_error = 0;
	decl = simdev_find(bh - 1)->value[0];
	simdev_find(bh - 1)->value[0] = (uint8_t)(decl & ~GATT_PROP_NOTIFY);
	setup();
	ATF_REQUIRE_EQ(1, R.ready);
	ATF_CHECK_EQ(1, R.nbattery);
	ATF_CHECK_EQ(85, R.battery);
	ATF_CHECK_EQ(0, le16dec(simdev_find(bh + 1)->value));
	teardown();
}

/* From the cache: read and turned on again; version 1 is refused. */
ATF_TC_WITHOUT_HEAD(battery_cached);
ATF_TC_BODY(battery_cached, tc)
{
	uint16_t bh;

	simmouse();
	ATF_REQUIRE((bh = battery_handle()) != 0);
	simdev_find(bh)->read_error = 0;
	discover_and_keep();
	le16enc(simdev_find(bh + 1)->value, 0);
	ATF_REQUIRE_EQ(2, cache[4]);		/* the version */
	cache[4] = 1;
	ATF_REQUIRE((gc = gatt_new(&gops, NULL, 23, "host", 0)) != NULL);
	ATF_REQUIRE((hp = hogp_new(gc, &hops, NULL)) != NULL);
	ATF_CHECK_EQ(-1, hogp_start_cached(hp, cache, cache_len));
	hogp_free(hp);
	gatt_free(gc);
	cache[4] = 2;
	ATF_REQUIRE_EQ(0, start_cached());
	simdev_run(gc);
	ATF_REQUIRE_EQ(1, R.ready);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(1, R.nbattery);
	ATF_CHECK_EQ(85, R.battery);
	ATF_CHECK_EQ(GATT_CCC_NOTIFY, le16dec(simdev_find(bh + 1)->value));
	end_conn();
}

/*
 * Task S1: the Service Changed and battery procedures end after ready().
 * A Service Changed indication just after ready() starts discovery again
 * while they are outstanding; their late ends leave the new setup alone.
 */
static int	sc_sent;

static void
sc_after_ready(uint8_t *r __unused, size_t *n __unused)
{

	if (R.ready == 1 && !sc_sent) {
		sc_sent = 1;
		indicate(sc_handle(), "\x01\x00\xff\xff", 4);
	}
}

ATF_TC_WITHOUT_HEAD(late_after_rediscover);
ATF_TC_BODY(late_after_rediscover, tc)
{
	const struct hogp_service *svc;
	uint16_t bh;

	simmouse();
	ATF_REQUIRE((bh = battery_handle()) != 0);
	simdev_find(bh)->read_error = 0;
	discover_and_keep();
	sc_sent = 0;
	S.corrupt = sc_after_ready;
	ATF_REQUIRE_EQ(0, start_cached());
	simdev_run(gc);
	S.corrupt = NULL;
	ATF_REQUIRE(sc_sent);
	ATF_CHECK_EQ(4, R.requests_at_ready);
	/* Found again and ready again, once, as after any Service Changed */
	ATF_CHECK_EQ(2, R.ready);
	ATF_CHECK_EQ_MSG(0, R.error, "error %d, phase %s", R.error,
	    hogp_phase(hp));
	ATF_CHECK(hogp_discovered(hp));
	ATF_REQUIRE((svc = hogp_service(hp, 0)) != NULL);
	ATF_CHECK(svc->usable);
	ATF_CHECK_EQ(4, svc->ninput);
	ATF_CHECK(R.nbattery >= 1);
	ATF_CHECK_EQ(85, R.battery);
	notify(h_report[1], "\x01\x02\x00\x03\x00\x00\x00", 7);
	ATF_CHECK_EQ(1, R.npackets);
	end_conn();
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, battery_read);
	ATF_TP_ADD_TC(tp, battery_read_refused);
	ATF_TP_ADD_TC(tp, battery_odd);
	ATF_TP_ADD_TC(tp, battery_cached);
	ATF_TP_ADD_TC(tp, late_after_rediscover);

	ATF_TP_ADD_TC(tp, setup_mouse);
	ATF_TP_ADD_TC(tp, input_packets);
	ATF_TP_ADD_TC(tp, output_report);
	ATF_TP_ADD_TC(tp, no_report_ids);
	ATF_TP_ADD_TC(tp, read_report_map);
	ATF_TP_ADD_TC(tp, no_hid_service);
	ATF_TP_ADD_TC(tp, bad_report_reference);
	ATF_TP_ADD_TC(tp, cccd_write_refused);
	ATF_TP_ADD_TC(tp, two_hid_services);
	ATF_TP_ADD_TC(tp, report_map_per_service);
	ATF_TP_ADD_TC(tp, unusable_service_skipped);
	ATF_TP_ADD_TC(tp, free_turns_off);
	ATF_TP_ADD_TC(tp, timeout_during_setup);
	ATF_TP_ADD_TC(tp, send_failure_at_start);
	ATF_TP_ADD_TC(tp, cache_used);
	ATF_TP_ADD_TC(tp, cache_hash);
	ATF_TP_ADD_TC(tp, service_changed);
	ATF_TP_ADD_TC(tp, cache_damaged);
	ATF_TP_ADD_TC(tp, cache_verify);

	return (atf_no_error());
}
