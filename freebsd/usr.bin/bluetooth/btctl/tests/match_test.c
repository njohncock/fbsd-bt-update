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
 * btctl's naming of devices (task E6a, docs/settings.md): an ID as it
 * is; otherwise a name or alias that must be one device's only.
 */

#include <stdio.h>
#include <string.h>

#include <atf-c.h>

#include "match.h"

ATF_TC_WITHOUT_HEAD(ids);
ATF_TC_BODY(ids, tc)
{
	ATF_CHECK(match_is_id("a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1"));
	ATF_CHECK(match_is_id("A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1A1"));
	ATF_CHECK(!match_is_id("a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a"));
	ATF_CHECK(!match_is_id("a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a"));
	ATF_CHECK(!match_is_id("g1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1"));
	ATF_CHECK(!match_is_id(""));
	ATF_CHECK(!match_is_id("Mouse"));
}

ATF_TC_WITHOUT_HEAD(names);
ATF_TC_BODY(names, tc)
{
	static const struct match_dev d[] = {
		{ "01", "Mouse", NULL },
		{ "02", "Keyboard", "Desk" },
		{ "03", "Thermometer", NULL },
		{ "04", "Thermometer", "Garden" },
	};

	ATF_CHECK_EQ(0, match_device("Mouse", d, 4));
	ATF_CHECK_EQ(1, match_device("Keyboard", d, 4));
	ATF_CHECK_EQ(1, match_device("Desk", d, 4));	/* by alias */
	ATF_CHECK_EQ(3, match_device("Garden", d, 4));
	/* Exactly: no other case, no part. */
	ATF_CHECK_EQ(MATCH_NONE, match_device("mouse", d, 4));
	ATF_CHECK_EQ(MATCH_NONE, match_device("Mous", d, 4));
	ATF_CHECK_EQ(MATCH_NONE, match_device("", d, 4));
	ATF_CHECK_EQ(MATCH_NONE, match_device("Mouse", d, 0));
	/* Two devices of the same name: refused, though one has an alias. */
	ATF_CHECK_EQ(MATCH_SEVERAL, match_device("Thermometer", d, 4));
}

/* One device's alias that is another's name: both match, refused. */
ATF_TC_WITHOUT_HEAD(alias_and_name);
ATF_TC_BODY(alias_and_name, tc)
{
	static const struct match_dev d[] = {
		{ "01", "Mouse", NULL },
		{ "02", "Trackball", "Mouse" },
	};

	ATF_CHECK_EQ(MATCH_SEVERAL, match_device("Mouse", d, 2));
	ATF_CHECK_EQ(1, match_device("Trackball", d, 2));
}

/*
 * A scan's found devices (D129): one entry for each ID, its name from the
 * first report that has one, chosen among by name.
 */
#define	ID_A	"0123456789abcdef0123456789abcdef"
#define	ID_B	"fedcba9876543210fedcba9876543210"
#define	ID_C	"00000000000000000000000000000001"

ATF_TC_WITHOUT_HEAD(found_list);
ATF_TC_BODY(found_list, tc)
{
	struct match_list l;

	memset(&l, 0, sizeof(l));
	/* Found before its name came: no match yet. */
	ATF_REQUIRE_EQ(0, match_list_put(&l, ID_A, NULL, -60));
	ATF_CHECK_EQ(1, (int)l.n);
	ATF_CHECK_EQ(MATCH_NONE, match_device("KM BT5.0", l.d, l.n));
	/* The same ID with its name: still one entry, now matched. */
	ATF_REQUIRE_EQ(0, match_list_put(&l, ID_A, "KM BT5.0", 127));
	ATF_CHECK_EQ(1, (int)l.n);
	ATF_CHECK_EQ(0, match_device("KM BT5.0", l.d, l.n));
	ATF_CHECK_EQ(-60, l.signal[0]);		/* 127: not known, kept */
	/* An empty name does not take a name away. */
	ATF_REQUIRE_EQ(0, match_list_put(&l, ID_A, "", -50));
	ATF_CHECK_EQ(0, match_device("KM BT5.0", l.d, l.n));
	ATF_CHECK_EQ(-50, l.signal[0]);
	/* Another device, another name. */
	ATF_REQUIRE_EQ(0, match_list_put(&l, ID_B, "Speaker", -70));
	ATF_CHECK_EQ(2, (int)l.n);
	ATF_CHECK_EQ(0, match_device("KM BT5.0", l.d, l.n));
	ATF_CHECK_EQ(1, match_device("Speaker", l.d, l.n));
	/* Not a prefix, and case counts. */
	ATF_CHECK_EQ(MATCH_NONE, match_device("KM", l.d, l.n));
	ATF_CHECK_EQ(MATCH_NONE, match_device("km bt5.0", l.d, l.n));
	/* A second device with the same name: refused. */
	ATF_REQUIRE_EQ(0, match_list_put(&l, ID_C, "KM BT5.0", -80));
	ATF_CHECK_EQ(MATCH_SEVERAL, match_device("KM BT5.0", l.d, l.n));
	match_list_free(&l);
	ATF_CHECK_EQ(0, (int)l.n);
	ATF_CHECK(l.d == NULL);
}

/* Many devices: the list grows past its first allocation. */
ATF_TC_WITHOUT_HEAD(found_list_grows);
ATF_TC_BODY(found_list_grows, tc)
{
	struct match_list l;
	char id[MATCH_ID_LEN + 1], name[16];
	int i;

	memset(&l, 0, sizeof(l));
	for (i = 0; i < 100; i++) {
		snprintf(id, sizeof(id), "%032x", i);
		snprintf(name, sizeof(name), "Device %d", i);
		ATF_REQUIRE_EQ(0, match_list_put(&l, id, name, -i));
	}
	ATF_CHECK_EQ(100, (int)l.n);
	ATF_CHECK_EQ(73, match_device("Device 73", l.d, l.n));
	ATF_CHECK_EQ(-73, l.signal[73]);
	match_list_free(&l);
}

/* K367: what a scan shows, and what pairing by name shows. */
ATF_TC_WITHOUT_HEAD(shown);
ATF_TC_BODY(shown, tc)
{
	/* A scan: everything. */
	ATF_CHECK(match_shown(NULL, false, "TV"));
	ATF_CHECK(match_shown(NULL, false, NULL));
	/* Pairing by name, still scanning: only that name, exactly. */
	ATF_CHECK(match_shown("KM BT5.0", false, "KM BT5.0"));
	ATF_CHECK(!match_shown("KM BT5.0", false, "TV"));
	ATF_CHECK(!match_shown("KM BT5.0", false, "km bt5.0"));
	ATF_CHECK(!match_shown("KM BT5.0", false, "KM BT5.0 "));
	ATF_CHECK(!match_shown("KM BT5.0", false, NULL));
	/* Once the pairing has begun: nothing. */
	ATF_CHECK(!match_shown("KM BT5.0", true, "KM BT5.0"));
	ATF_CHECK(!match_shown("KM BT5.0", true, "TV"));
	ATF_CHECK(!match_shown(NULL, true, "TV"));
}

/* Handles: decimal or 0x hex; a leading 0 is refused, not octal. */
ATF_TC_WITHOUT_HEAD(handles);
ATF_TC_BODY(handles, tc)
{
	unsigned h;
	bool octal;

	ATF_CHECK(match_handle("42", &h, &octal) == 0 && h == 42);
	ATF_CHECK(match_handle("0x002a", &h, &octal) == 0 && h == 0x2a);
	ATF_CHECK(match_handle("0X2A", &h, &octal) == 0 && h == 0x2a);
	ATF_CHECK(match_handle("0xffff", &h, &octal) == 0 && h == 0xffff);
	ATF_CHECK(match_handle("65535", &h, &octal) == 0 && h == 65535);
	ATF_CHECK(match_handle("1", &h, &octal) == 0 && h == 1);

	ATF_CHECK(match_handle("0030", &h, &octal) == -1 && octal);
	ATF_CHECK(match_handle("00", &h, &octal) == -1 && octal);

	ATF_CHECK(match_handle("0", &h, &octal) == -1 && !octal);
	ATF_CHECK(match_handle("0x0", &h, &octal) == -1 && !octal);
	ATF_CHECK(match_handle("0x", &h, &octal) == -1 && !octal);
	ATF_CHECK(match_handle("", &h, &octal) == -1 && !octal);
	ATF_CHECK(match_handle("65536", &h, &octal) == -1 && !octal);
	ATF_CHECK(match_handle("0x10000", &h, &octal) == -1 && !octal);
	ATF_CHECK(match_handle("99999999999999999999", &h, &octal) == -1);
	ATF_CHECK(match_handle("-1", &h, &octal) == -1 && !octal);
	ATF_CHECK(match_handle(" 42", &h, &octal) == -1);
	ATF_CHECK(match_handle("42 ", &h, &octal) == -1);
	ATF_CHECK(match_handle("2a", &h, &octal) == -1);
	ATF_CHECK(match_handle("0x2g", &h, &octal) == -1);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, ids);
	ATF_TP_ADD_TC(tp, names);
	ATF_TP_ADD_TC(tp, alias_and_name);
	ATF_TP_ADD_TC(tp, found_list);
	ATF_TP_ADD_TC(tp, found_list_grows);
	ATF_TP_ADD_TC(tp, shown);
	ATF_TP_ADD_TC(tp, handles);
	return (atf_no_error());
}
