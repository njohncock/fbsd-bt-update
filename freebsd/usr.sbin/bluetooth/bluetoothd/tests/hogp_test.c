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
 * database laid out like a typical LE mouse's.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <string.h>

#include <atf-c.h>

#include "gatt.h"
#include "hogp.h"
#include "simdev.h"

static struct gatt_client	*gc;
static struct hogp		*hp;

static struct {
	int		ready, error;
	uint8_t		packet[600];
	size_t		len;
	int		npackets;
	int		index;		/* the last report's service */
} R;

/* Handles in the mouse database */
static uint16_t h_report[5], h_cccd[5], h_ref[5], h_boot, h_boot_cccd;
static uint16_t h_map;
static uint8_t map[189];

static const struct gatt_ops gops = { simdev_send, NULL };

static void
on_ready(void *arg __unused, int error)
{

	R.ready++;
	R.error = error;
}

static void
on_input(void *arg __unused, int index, const uint8_t *p, size_t len)
{

	R.npackets++;
	R.index = index;
	memcpy(R.packet, p, len);
	R.len = len;
}

static const struct hogp_ops hops = { on_ready, on_input };

/* A Report characteristic with a CCC (if input) and a Report Reference */
static int
report(int i, uint8_t props, uint8_t id, uint8_t type)
{
	uint8_t ref[2] = { id, type };

	h_report[i] = simdev_characteristic(props, 0x2a4d, NULL,
	    "\0\0\0\0\0\0\0", 7)->handle;
	if (type == HOGP_REPORT_INPUT) {
		struct sattr *a = simdev_add(GATT_UUID_CCC, "\0\0", 2);

		a->writable = 1;
		h_cccd[i] = a->handle;
	}
	h_ref[i] = simdev_add(0x2908, ref, 2)->handle;
	return (h_report[i]);
}

static void
hid_service(int with_boot)
{
	struct sattr *svc, *a;
	size_t i;

	svc = simdev_service("\x12\x18", 2);
	a = simdev_characteristic(GATT_PROP_READ | GATT_PROP_WRITE_NO_RSP,
	    0x2a4e, NULL, "\x01", 1);
	a->writable = 1;
	/* As on the mouse: IDs 2, 1, 3, 4 in, 2 out */
	report(0, GATT_PROP_READ | GATT_PROP_NOTIFY, 2, HOGP_REPORT_INPUT);
	report(1, GATT_PROP_READ | GATT_PROP_WRITE | GATT_PROP_NOTIFY, 1,
	    HOGP_REPORT_INPUT);
	report(2, GATT_PROP_READ | GATT_PROP_NOTIFY, 3, HOGP_REPORT_INPUT);
	report(3, GATT_PROP_READ | GATT_PROP_NOTIFY, 4, HOGP_REPORT_INPUT);
	report(4, GATT_PROP_READ | GATT_PROP_WRITE | GATT_PROP_WRITE_NO_RSP,
	    2, HOGP_REPORT_OUTPUT);
	S.db[h_report[4] - 1].writable = 1;
	for (i = 0; i < sizeof(map); i++)
		map[i] = (uint8_t)(i * 7);
	h_map = simdev_characteristic(GATT_PROP_READ, 0x2a4b, NULL, map,
	    sizeof(map))->handle;
	if (with_boot) {
		h_boot = simdev_characteristic(GATT_PROP_READ |
		    GATT_PROP_WRITE | GATT_PROP_NOTIFY, 0x2a33, NULL,
		    "\0\0\0\0\0\0\0\0", 8)->handle;
		a = simdev_add(GATT_UUID_CCC, "\x01\x00", 2);
		a->writable = 1;
		h_boot_cccd = a->handle;
	}
	simdev_characteristic(GATT_PROP_READ, 0x2a4a, NULL, "\x01\x01\x00\x03",
	    4);
	simdev_end_service(svc);
}

static void
mouse(void)
{
	struct sattr *svc;

	simdev_reset();
	svc = simdev_service("\x00\x18", 2);
	simdev_characteristic(GATT_PROP_READ, 0x2a00, NULL, "LE Mouse", 8);
	simdev_characteristic(GATT_PROP_READ, 0x2a01, NULL, "\xc2\x03", 2);
	simdev_end_service(svc);
	svc = simdev_service("\x01\x18", 2);
	simdev_characteristic(GATT_PROP_INDICATE, 0x2a05, NULL, "\0\0\0\0", 4);
	simdev_add(GATT_UUID_CCC, "\0\0", 2)->writable = 1;
	simdev_end_service(svc);
	svc = simdev_service("\x0a\x18", 2);
	simdev_characteristic(GATT_PROP_READ, 0x2a29, NULL, "YiChip", 6);
	simdev_characteristic(GATT_PROP_READ, 0x2a50, NULL,
	    "\x02\x35\x12\x22\xaa\x01\x00", 7);
	simdev_end_service(svc);
	hid_service(1);
	/* Battery, with the HID Control Point inside it, as on the mouse */
	svc = simdev_service("\x0f\x18", 2);
	simdev_characteristic(GATT_PROP_READ | GATT_PROP_NOTIFY, 0x2a19, NULL,
	    "\x55", 1)->read_error = 0x0a;
	simdev_add(GATT_UUID_CCC, "\0\0", 2)->writable = 1;
	simdev_characteristic(GATT_PROP_WRITE_NO_RSP, 0x2a4c, NULL, "\0", 1);
	simdev_end_service(svc);
}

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

	mouse();
	setup();
	ATF_REQUIRE_EQ(1, R.ready);
	ATF_CHECK_EQ(0, R.error);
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

	mouse();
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

	mouse();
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
	report(0, GATT_PROP_READ | GATT_PROP_NOTIFY, 0, HOGP_REPORT_INPUT);
	report(1, GATT_PROP_READ | GATT_PROP_WRITE, 0, HOGP_REPORT_OUTPUT);
	S.db[h_report[1] - 1].writable = 1;
	simdev_characteristic(GATT_PROP_READ, 0x2a4b, NULL, "\x05\x01", 2);
	simdev_characteristic(GATT_PROP_READ, 0x2a4a, NULL, "\x11\x01\x00\x00",
	    4);
	simdev_end_service(svc);
	setup();
	ATF_REQUIRE_EQ(0, R.error);
	ATF_CHECK(!hogp_info(hp)->have_pnp);
	ATF_CHECK(!hogp_info(hp)->have_battery);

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

	mouse();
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

	mouse();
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

		report(0, GATT_PROP_READ | GATT_PROP_NOTIFY, 1,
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

	mouse();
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
	hid_service(0);
	in0 = h_report[1];
	out0 = h_report[4];
	cccd0 = h_cccd[1];
	hid_service(0);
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
	hid_service(0);
	map0 = h_map;
	hid_service(0);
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
	hid_service(0);
	S.db[h_map - 1].read_error = 0x02;	/* Read Not Permitted */
	in0 = h_report[1];
	cccd0 = h_cccd[1];
	hid_service(0);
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
	hid_service(0);
	for (i = 0; i < 4; i++)
		refs0[i] = h_ref[i];
	hid_service(0);
	for (i = 0; i < 4; i++)
		S.db[refs0[i] - 1].read_error = 0x02;
	setup();
	ATF_REQUIRE_EQ(0, R.error);
	ATF_CHECK(!hogp_service(hp, 0)->usable);
	ATF_CHECK(hogp_service(hp, 1)->usable);
	teardown();

	/* Neither service can be used */
	simdev_reset();
	hid_service(0);
	S.db[h_map - 1].read_error = 0x02;
	hid_service(0);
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

	mouse();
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

	mouse();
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

	mouse();
	S.send_fails = 1;
	setup();
	ATF_CHECK_EQ(1, R.ready);
	ATF_CHECK_EQ(GATT_ERR_CLOSED, R.error);
	teardown();
}

ATF_TP_ADD_TCS(tp)
{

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

	return (atf_no_error());
}
