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
 * Release reports (task F3a): hand-built Report Maps and the owner's two
 * devices' maps, checked byte by byte; maps libusbhid cannot lay out,
 * refused; and random bytes, which must never crash it.  Items are written as libusbhid reads them
 * (parse.c:268 to 309): the prefix byte is tag << 4 | type << 2 | size,
 * type 0 Main, 1 Global, 2 Local; Main Input is tag 8, its data the
 * HIO_* flags (sys/dev/hid/hid.h:185), Collection 10, End Collection
 * 12; Global Usage Page 0, Logical Minimum 1, Maximum 2, Report Size 7,
 * Report ID 8, Report Count 9; Local Usage 0, Usage Minimum 1, Maximum 2.
 * Usage pages and usages are those of sys/dev/hid/hid.h.
 */

#include <sys/param.h>

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <atf-c.h>

#include "hid_abilities.h"
#include "hid_release.h"

#define	CHECK_REPORT(map, last, want, written) do {			\
	struct hid_release_info info_;					\
	uint8_t out_[sizeof(last)];					\
									\
	ATF_REQUIRE_EQ(0, hid_release_check(map, sizeof(map), &info_));	\
	ATF_CHECK_EQ((written), hid_release_report(map, sizeof(map),	\
	    &info_, last, sizeof(last), out_));				\
	ATF_CHECK_MSG(memcmp(out_, want, sizeof(last)) == 0,		\
	    "release report differs");					\
} while (0)

/* A mouse: three buttons, five bits of padding, X, Y and a wheel. */
static const uint8_t MOUSE[] = {
	0x05, 0x01,		/* Usage Page, Generic Desktop */
	0x09, 0x02,		/* Usage, Mouse */
	0xa1, 0x01,		/* Collection, Application */
	0x09, 0x01,		/*  Usage, Pointer */
	0xa1, 0x00,		/*  Collection, Physical */
	0x05, 0x09,		/*   Usage Page, Button */
	0x19, 0x01, 0x29, 0x03,	/*   Usage Minimum 1, Maximum 3 */
	0x15, 0x00, 0x25, 0x01,	/*   Logical 0 to 1 */
	0x95, 0x03, 0x75, 0x01,	/*   Count 3, Size 1 */
	0x81, 0x02,		/*   Input, Variable */
	0x95, 0x01, 0x75, 0x05,	/*   Count 1, Size 5 */
	0x81, 0x01,		/*   Input, Constant */
	0x05, 0x01,		/*   Usage Page, Generic Desktop */
	0x09, 0x30, 0x09, 0x31,	/*   Usage X, Y */
	0x09, 0x38,		/*   Usage Wheel */
	0x15, 0x81, 0x25, 0x7f,	/*   Logical -127 to 127 */
	0x75, 0x08, 0x95, 0x03,	/*   Size 8, Count 3 */
	0x81, 0x06,		/*   Input, Variable, Relative */
	0xc0, 0xc0,
};

/* A keyboard, report ID 1: modifiers, a constant byte, six keys. */
static const uint8_t KEYBOARD[] = {
	0x05, 0x01, 0x09, 0x06,	/* Generic Desktop, Keyboard */
	0xa1, 0x01,
	0x85, 0x01,		/* Report ID 1 */
	0x05, 0x07,		/* Usage Page, Keyboard */
	0x19, 0xe0, 0x29, 0xe7,
	0x15, 0x00, 0x25, 0x01,
	0x75, 0x01, 0x95, 0x08,
	0x81, 0x02,		/* modifiers, Variable */
	0x95, 0x01, 0x75, 0x08,
	0x81, 0x01,		/* reserved, Constant */
	0x95, 0x06, 0x75, 0x08,
	0x15, 0x00, 0x25, 0x65,
	0x19, 0x00, 0x29, 0x65,
	0x81, 0x00,		/* six keys, an array */
	0xc0,
};

/* A gamepad: a hat with a null state, a stick, four buttons. */
static const uint8_t GAMEPAD[] = {
	0x05, 0x01, 0x09, 0x05,	/* Generic Desktop, Gamepad */
	0xa1, 0x01,
	0x09, 0x39,		/* Hat Switch */
	0x15, 0x00, 0x25, 0x07,
	0x75, 0x04, 0x95, 0x01,
	0x81, 0x42,		/* Input, Variable, Null State */
	0x81, 0x01,		/* four bits of padding */
	0x09, 0x30, 0x09, 0x31,	/* X, Y */
	0x15, 0x00, 0x26, 0xff, 0x00,	/* Logical 0 to 255 */
	0x75, 0x08, 0x95, 0x02,
	0x81, 0x02,		/* Input, Variable, absolute */
	0x05, 0x09, 0x19, 0x01, 0x29, 0x04,
	0x15, 0x00, 0x25, 0x01,
	0x75, 0x01, 0x95, 0x04,
	0x81, 0x02,
	0x95, 0x01, 0x75, 0x04,
	0x81, 0x01,
	0xc0,
};

/* A mouse with report ID 1 and consumer keys with report ID 2. */
static const uint8_t TWO_IDS[] = {
	0x05, 0x01, 0x09, 0x02, 0xa1, 0x01,
	0x85, 0x01,
	0x05, 0x09, 0x19, 0x01, 0x29, 0x08,
	0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08,
	0x81, 0x02,
	0x05, 0x01, 0x09, 0x30, 0x09, 0x31,
	0x15, 0x81, 0x25, 0x7f, 0x75, 0x08, 0x95, 0x02,
	0x81, 0x06,
	0xc0,
	0x05, 0x0c, 0x09, 0x01, 0xa1, 0x01,	/* Consumer Control */
	0x85, 0x02,
	0x15, 0x00, 0x26, 0xff, 0x03,
	0x19, 0x00, 0x2a, 0xff, 0x03,
	0x75, 0x10, 0x95, 0x01,
	0x81, 0x00,				/* one 16-bit key, an array */
	0xc0,
};

/*
 * The owner's two devices, read through hidraw on 2026-12-27 (K254):
 * the "KM BT5.0" mouse, report IDs 1 (a mouse with 16-bit movement, a
 * wheel and horizontal scrolling), 2 (a keyboard), 3 (consumer keys) and
 * 4 (system keys); and the Logitech K580 keyboard, report IDs 1 (a
 * keyboard), 3 (consumer keys), 4 (system keys) and 0x11 (a vendor
 * report of 19 bytes, usage page 0xFF43, an array by its flags).
 */
static const uint8_t KM_MOUSE[] = {
	0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x85, 0x01,
	0x09, 0x01, 0xa1, 0x00, 0x05, 0x09, 0x19, 0x01,
	0x29, 0x08, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01,
	0x95, 0x08, 0x81, 0x02, 0x05, 0x01, 0x09, 0x30,
	0x09, 0x31, 0x16, 0x01, 0xf8, 0x26, 0xff, 0x07,
	0x75, 0x10, 0x95, 0x02, 0x81, 0x06, 0x09, 0x38,
	0x15, 0x81, 0x25, 0x7f, 0x75, 0x08, 0x95, 0x01,
	0x81, 0x06, 0x05, 0x0c, 0x0a, 0x38, 0x02, 0x95,
	0x01, 0x81, 0x06, 0xc0, 0xc0, 0x05, 0x01, 0x09,
	0x06, 0xa1, 0x01, 0x85, 0x02, 0x75, 0x01, 0x95,
	0x08, 0x05, 0x07, 0x19, 0xe0, 0x29, 0xe7, 0x15,
	0x00, 0x25, 0x01, 0x81, 0x02, 0x95, 0x01, 0x75,
	0x08, 0x81, 0x03, 0x95, 0x05, 0x75, 0x01, 0x05,
	0x08, 0x19, 0x01, 0x29, 0x05, 0x91, 0x02, 0x95,
	0x01, 0x75, 0x03, 0x91, 0x03, 0x95, 0x06, 0x75,
	0x08, 0x15, 0x00, 0x26, 0xff, 0x00, 0x05, 0x07,
	0x19, 0x00, 0x29, 0xff, 0x81, 0x00, 0xc0, 0x05,
	0x0c, 0x09, 0x01, 0xa1, 0x01, 0x85, 0x03, 0x19,
	0x00, 0x2a, 0xff, 0x03, 0x15, 0x00, 0x26, 0xff,
	0x03, 0x95, 0x01, 0x75, 0x10, 0x81, 0x00, 0xc0,
	0x05, 0x01, 0x09, 0x80, 0xa1, 0x01, 0x85, 0x04,
	0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x03,
	0x19, 0x81, 0x29, 0x83, 0x81, 0x02, 0x95, 0x01,
	0x75, 0x05, 0x81, 0x03, 0xc0,
};

static const uint8_t K580[] = {
	0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x85, 0x01,
	0x05, 0x07, 0x19, 0xe0, 0x29, 0xe7, 0x15, 0x00,
	0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
	0x95, 0x05, 0x05, 0x08, 0x19, 0x01, 0x29, 0x05,
	0x91, 0x02, 0x95, 0x01, 0x75, 0x03, 0x91, 0x01,
	0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x26, 0xa4,
	0x00, 0x05, 0x07, 0x19, 0x00, 0x2a, 0xa4, 0x00,
	0x81, 0x00, 0xc0, 0x05, 0x0c, 0x09, 0x01, 0xa1,
	0x01, 0x85, 0x03, 0x75, 0x10, 0x95, 0x02, 0x15,
	0x01, 0x26, 0x8c, 0x02, 0x19, 0x01, 0x2a, 0x8c,
	0x02, 0x81, 0x60, 0xc0, 0x05, 0x01, 0x09, 0x80,
	0xa1, 0x01, 0x85, 0x04, 0x75, 0x02, 0x95, 0x01,
	0x15, 0x01, 0x25, 0x03, 0x09, 0x82, 0x09, 0x81,
	0x09, 0x83, 0x81, 0x60, 0x75, 0x06, 0x81, 0x03,
	0xc0, 0x06, 0x43, 0xff, 0x0a, 0x02, 0x02, 0xa1,
	0x01, 0x85, 0x11, 0x75, 0x08, 0x95, 0x13, 0x15,
	0x00, 0x26, 0xff, 0x00, 0x09, 0x02, 0x81, 0x00,
	0x09, 0x02, 0x91, 0x00, 0xc0,
};

ATF_TC_WITHOUT_HEAD(mouse);
ATF_TC_BODY(mouse, tc)
{
	struct hid_release_info info;
	/* Buttons 1 and 3, padding bits set, moving, the wheel turning. */
	const uint8_t last[] = { 0xa5, 0x10, 0xf0, 0x01 };
	const uint8_t want[] = { 0xa0, 0x00, 0x00, 0x00 };
	const uint8_t idle[] = { 0xa0, 0x00, 0x00, 0x00 };

	ATF_REQUIRE_EQ(0, hid_release_check(MOUSE, sizeof(MOUSE), &info));
	ATF_CHECK(!info.ids);
	ATF_CHECK_EQ(1, info.ninput);
	ATF_CHECK_EQ(0, info.input[0]);
	CHECK_REPORT(MOUSE, last, want, true);
	/* Nothing held: nothing to write. */
	CHECK_REPORT(MOUSE, idle, idle, false);
}

ATF_TC_WITHOUT_HEAD(keyboard);
ATF_TC_BODY(keyboard, tc)
{
	struct hid_release_info info;
	/* Left Shift with two keys down; the reserved byte is kept. */
	const uint8_t last[] = { 0x01, 0x02, 0xaa, 0x04, 0x05, 0, 0, 0, 0 };
	const uint8_t want[] = { 0x01, 0x00, 0xaa, 0, 0, 0, 0, 0, 0 };

	ATF_REQUIRE_EQ(0, hid_release_check(KEYBOARD, sizeof(KEYBOARD),
	    &info));
	ATF_CHECK(info.ids);
	ATF_CHECK_EQ(1, info.ninput);
	ATF_CHECK_EQ(1, info.input[0]);
	CHECK_REPORT(KEYBOARD, last, want, true);
}

/* bthid.md test 8: the stick stays where it was; the hat is let go. */
ATF_TC_WITHOUT_HEAD(gamepad);
ATF_TC_BODY(gamepad, tc)
{
	/* Hat 3, padding 0xf; stick to one side; buttons 1 and 3. */
	const uint8_t last[] = { 0xf3, 0x20, 0xe0, 0xf5 };
	/* Hat 8, one above its maximum; buttons 0; the rest as it was. */
	const uint8_t want[] = { 0xf8, 0x20, 0xe0, 0xf0 };

	CHECK_REPORT(GAMEPAD, last, want, true);
}

/* A null state with no value free beside the range stays unchanged. */
ATF_TC_WITHOUT_HEAD(null_state);
ATF_TC_BODY(null_state, tc)
{
	/* Hat 1 to 8: 9 is free. */
	static const uint8_t HAT_1_8[] = {
		0x05, 0x01, 0x09, 0x05, 0xa1, 0x01, 0x09, 0x39,
		0x15, 0x01, 0x25, 0x08, 0x75, 0x04, 0x95, 0x02,
		0x81, 0x42, 0xc0,
	};
	/* 0 to 15 in four bits: none free. */
	static const uint8_t HAT_FULL[] = {
		0x05, 0x01, 0x09, 0x05, 0xa1, 0x01, 0x09, 0x39,
		0x15, 0x00, 0x25, 0x0f, 0x75, 0x04, 0x95, 0x02,
		0x81, 0x42, 0xc0,
	};
	/* Signed, -7 to 7 in four bits: 8 does not fit, -8 does. */
	static const uint8_t HAT_SIGNED[] = {
		0x05, 0x01, 0x09, 0x05, 0xa1, 0x01, 0x09, 0x39,
		0x15, 0xf9, 0x25, 0x07, 0x75, 0x04, 0x95, 0x02,
		0x81, 0x42, 0xc0,
	};
	const uint8_t last[] = { 0x53 };
	const uint8_t want_1_8[] = { 0x99 };
	const uint8_t want_signed[] = { 0x88 };

	CHECK_REPORT(HAT_1_8, last, want_1_8, true);
	CHECK_REPORT(HAT_FULL, last, last, false);
	CHECK_REPORT(HAT_SIGNED, last, want_signed, true);
}

/* Each report ID's fields only; a report of another ID is untouched. */
ATF_TC_WITHOUT_HEAD(two_ids);
ATF_TC_BODY(two_ids, tc)
{
	struct hid_release_info info;
	const uint8_t mouse[] = { 0x01, 0x03, 0x05, 0xfb };
	const uint8_t mouse_want[] = { 0x01, 0x00, 0x00, 0x00 };
	const uint8_t keys[] = { 0x02, 0xe9, 0x00 };
	const uint8_t keys_want[] = { 0x02, 0x00, 0x00 };
	const uint8_t other[] = { 0x05, 0xff, 0xff };

	ATF_REQUIRE_EQ(0, hid_release_check(TWO_IDS, sizeof(TWO_IDS),
	    &info));
	ATF_CHECK(info.ids);
	ATF_REQUIRE_EQ(2, info.ninput);
	ATF_CHECK_EQ(1, info.input[0]);
	ATF_CHECK_EQ(2, info.input[1]);
	CHECK_REPORT(TWO_IDS, mouse, mouse_want, true);
	CHECK_REPORT(TWO_IDS, keys, keys_want, true);
	CHECK_REPORT(TWO_IDS, other, other, false);
}

/* A report shorter than the map says: what it does not reach is kept. */
ATF_TC_WITHOUT_HEAD(short_report);
ATF_TC_BODY(short_report, tc)
{
	struct hid_release_info info;
	const uint8_t last[] = { 0x01, 0x02, 0xaa, 0x04 };
	const uint8_t want[] = { 0x01, 0x00, 0xaa, 0x04 };
	uint8_t out[sizeof(last)];
	const uint8_t id_only[] = { 0x01 };
	uint8_t out1[1];

	ATF_REQUIRE_EQ(0, hid_release_check(KEYBOARD, sizeof(KEYBOARD),
	    &info));
	/* Modifiers released; the six-key array does not fit; kept. */
	ATF_CHECK(hid_release_report(KEYBOARD, sizeof(KEYBOARD), &info, last,
	    sizeof(last), out));
	ATF_CHECK(memcmp(out, want, sizeof(out)) == 0);
	ATF_CHECK(!hid_release_report(KEYBOARD, sizeof(KEYBOARD), &info,
	    id_only, sizeof(id_only), out1));
}

/* The owner's mouse: every report ID let go, padding kept. */
ATF_TC_WITHOUT_HEAD(km_mouse);
ATF_TC_BODY(km_mouse, tc)
{
	struct hid_release_info info;
	/* Left button, X 16, Y -16, the wheel and the pan turning. */
	const uint8_t m[] = { 0x01, 0x01, 0x10, 0x00, 0xf0, 0xff, 0x01, 0xff };
	const uint8_t m_want[] = { 0x01, 0, 0, 0, 0, 0, 0, 0 };
	/* Left Shift and A; the constant byte kept. */
	const uint8_t k[] = { 0x02, 0x02, 0x55, 0x04, 0, 0, 0, 0, 0 };
	const uint8_t k_want[] = { 0x02, 0x00, 0x55, 0, 0, 0, 0, 0, 0 };
	const uint8_t c[] = { 0x03, 0xe9, 0x00 };
	const uint8_t c_want[] = { 0x03, 0x00, 0x00 };
	/* Power held, the padding bits set. */
	const uint8_t sy[] = { 0x04, 0xf9 };
	const uint8_t sy_want[] = { 0x04, 0xf8 };

	ATF_REQUIRE_EQ(0, hid_release_check(KM_MOUSE, sizeof(KM_MOUSE),
	    &info));
	ATF_CHECK(info.ids);
	ATF_REQUIRE_EQ(4, info.ninput);
	ATF_CHECK(info.input[0] == 1 && info.input[1] == 2 &&
	    info.input[2] == 3 && info.input[3] == 4);
	CHECK_REPORT(KM_MOUSE, m, m_want, true);
	CHECK_REPORT(KM_MOUSE, k, k_want, true);
	CHECK_REPORT(KM_MOUSE, c, c_want, true);
	CHECK_REPORT(KM_MOUSE, sy, sy_want, true);
	CHECK_REPORT(KM_MOUSE, m_want, m_want, false);
}

/* The owner's keyboard. */
ATF_TC_WITHOUT_HEAD(k580);
ATF_TC_BODY(k580, tc)
{
	struct hid_release_info info;
	/* Left Shift with A and B; no constant byte in this one. */
	const uint8_t k[] = { 0x01, 0x02, 0x04, 0x05, 0, 0, 0, 0 };
	const uint8_t k_want[] = { 0x01, 0, 0, 0, 0, 0, 0, 0 };
	/* Two consumer keys: arrays with a null state, set to 0. */
	const uint8_t c[] = { 0x03, 0xe9, 0x00, 0xea, 0x00 };
	const uint8_t c_want[] = { 0x03, 0, 0, 0, 0 };
	/* A system key, two bits, the padding bits set and kept. */
	const uint8_t sy[] = { 0x04, 0xfd };
	const uint8_t sy_want[] = { 0x04, 0xfc };
	/* The vendor report is left alone (D142): nothing to write. */
	uint8_t v[20];

	ATF_REQUIRE_EQ(0, hid_release_check(K580, sizeof(K580), &info));
	ATF_CHECK(info.ids);
	ATF_REQUIRE_EQ(4, info.ninput);
	ATF_CHECK(info.input[0] == 1 && info.input[1] == 3 &&
	    info.input[2] == 4 && info.input[3] == 0x11);
	CHECK_REPORT(K580, k, k_want, true);
	CHECK_REPORT(K580, c, c_want, true);
	CHECK_REPORT(K580, sy, sy_want, true);
	memset(v, 0x33, sizeof(v));
	v[0] = 0x11;
	CHECK_REPORT(K580, v, v, false);
}

/*
 * Task F3b: abilities from top-level Application collections (D144).
 * Digitizers: Usage Page 0x0D, Touch Screen 0x04, Touch Pad 0x05, Pen
 * 0x02 (hid.h:46, 125 to 127).
 */
ATF_TC_WITHOUT_HEAD(abilities);
ATF_TC_BODY(abilities, tc)
{
	static const uint8_t DIGITIZERS[] = {
		0x05, 0x0d, 0x09, 0x05, 0xa1, 0x01, 0xc0,	/* Touch Pad */
		0x05, 0x0d, 0x09, 0x02, 0xa1, 0x01, 0xc0,	/* Pen */
		0x05, 0x0d, 0x09, 0x04, 0xa1, 0x01, 0xc0,	/* Touch Screen */
	};
	/* A Keyboard usage on a Physical collection, and nested: none. */
	static const uint8_t NOT_TOP[] = {
		0x05, 0x01, 0x09, 0x06, 0xa1, 0x00, 0xc0,
		0x05, 0x01, 0x09, 0x02, 0xa1, 0x01,
		0x09, 0x06, 0xa1, 0x01, 0xc0,
		0xc0,
	};
	/* A vendor collection only. */
	static const uint8_t VENDOR[] = {
		0x06, 0x43, 0xff, 0x0a, 0x02, 0x02, 0xa1, 0x01, 0xc0,
	};
	char text[128];

	ATF_CHECK_EQ(HID_AB_POINTER, hid_abilities(MOUSE, sizeof(MOUSE)));
	ATF_CHECK_EQ(HID_AB_KEYBOARD, hid_abilities(KEYBOARD,
	    sizeof(KEYBOARD)));
	ATF_CHECK_EQ(HID_AB_GAMEPAD, hid_abilities(GAMEPAD, sizeof(GAMEPAD)));
	ATF_CHECK_EQ(HID_AB_POINTER | HID_AB_CONSUMER_KEYS,
	    hid_abilities(TWO_IDS, sizeof(TWO_IDS)));
	ATF_CHECK_EQ(HID_AB_TOUCH | HID_AB_PEN, hid_abilities(DIGITIZERS,
	    sizeof(DIGITIZERS)));
	ATF_CHECK_EQ(HID_AB_POINTER, hid_abilities(NOT_TOP, sizeof(NOT_TOP)));
	ATF_CHECK_EQ(0, hid_abilities(VENDOR, sizeof(VENDOR)));
	ATF_CHECK_EQ(0, hid_abilities(MOUSE, 0));

	/* The owner's devices (K254). */
	hid_abilities_text(hid_abilities(KM_MOUSE, sizeof(KM_MOUSE)), text,
	    sizeof(text));
	ATF_CHECK_STREQ("pointer,keyboard,system-keys,consumer-keys", text);
	hid_abilities_text(hid_abilities(K580, sizeof(K580)), text,
	    sizeof(text));
	ATF_CHECK_STREQ("keyboard,system-keys,consumer-keys", text);

	/* Every word, in order, and back. */
	hid_abilities_text(0x7f, text, sizeof(text));
	ATF_CHECK_STREQ("pointer,keyboard,gamepad,system-keys,consumer-keys,"
	    "touch,pen", text);
	ATF_CHECK_EQ(0x7f, hid_abilities_parse(text));
	hid_abilities_text(0, text, sizeof(text));
	ATF_CHECK_STREQ("", text);
	ATF_CHECK_EQ(0, hid_abilities_parse(""));
	ATF_CHECK_EQ(HID_AB_PEN | HID_AB_KEYBOARD,
	    hid_abilities_parse("pen,lasers,keyboard"));
	ATF_CHECK_EQ(HID_AB_POINTER, hid_abilities_parse("pointer,"));
	ATF_CHECK_EQ(0, hid_abilities_parse("pointe,pointerx"));
	/* Cut to fit, never past the end. */
	text[5] = 'x';
	hid_abilities_text(0x7f, text, 5);
	ATF_CHECK_EQ(4, strlen(text));
	ATF_CHECK_EQ('x', text[5]);
}

/* What libusbhid cannot lay out, or no field can be, is refused. */
ATF_TC_WITHOUT_HEAD(refused);
ATF_TC_BODY(refused, tc)
{
	struct hid_release_info info;
	/* Report Count 256, two bytes. */
	static const uint8_t COUNT_256[] = {
		0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x05, 0x07,
		0x19, 0x00, 0x29, 0xff, 0x15, 0x00, 0x25, 0x01,
		0x75, 0x01, 0x96, 0x00, 0x01, 0x81, 0x02, 0xc0,
	};
	/* Report Count 255: accepted. */
	static const uint8_t COUNT_255[] = {
		0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x05, 0x07,
		0x19, 0x00, 0x29, 0xfe, 0x15, 0x00, 0x25, 0x01,
		0x75, 0x01, 0x95, 0xff, 0x81, 0x02, 0xc0,
	};
	/* A 33-bit field. */
	static const uint8_t SIZE_33[] = {
		0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x09, 0x30,
		0x75, 0x21, 0x95, 0x01, 0x81, 0x02, 0xc0,
	};
	/* A negative size, four bytes. */
	static const uint8_t SIZE_NEG[] = {
		0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x09, 0x30,
		0x77, 0xff, 0xff, 0xff, 0xff, 0x95, 0x01, 0x81, 0x01, 0xc0,
	};
	/* Report ID 256. */
	static const uint8_t ID_256[] = {
		0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x86, 0x00, 0x01,
		0x09, 0x30, 0x75, 0x08, 0x95, 0x01, 0x81, 0x02, 0xc0,
	};
	/* An input field before the first report ID, then one with it. */
	static const uint8_t MIXED[] = {
		0x05, 0x01, 0x09, 0x02, 0xa1, 0x01,
		0x09, 0x30, 0x75, 0x08, 0x95, 0x01, 0x81, 0x02,
		0x85, 0x01,
		0x09, 0x31, 0x75, 0x08, 0x95, 0x01, 0x81, 0x02,
		0xc0,
	};
	uint8_t many[64 * 8 + 8];
	size_t n;
	int id;

	ATF_CHECK_EQ(EINVAL, hid_release_check(MOUSE, 0, &info));
	ATF_CHECK_EQ(EINVAL, hid_release_check(COUNT_256, sizeof(COUNT_256),
	    &info));
	ATF_CHECK_EQ(0, hid_release_check(COUNT_255, sizeof(COUNT_255),
	    &info));
	ATF_CHECK_EQ(EINVAL, hid_release_check(SIZE_33, sizeof(SIZE_33),
	    &info));
	ATF_CHECK_EQ(EINVAL, hid_release_check(SIZE_NEG, sizeof(SIZE_NEG),
	    &info));
	ATF_CHECK_EQ(EINVAL, hid_release_check(ID_256, sizeof(ID_256),
	    &info));
	ATF_CHECK_EQ(EINVAL, hid_release_check(MIXED, sizeof(MIXED),
	    &info));

	/* 63 report IDs are placed; a 64th is not. */
	for (id = 63; id <= 64; id++) {
		n = 0;
		many[n++] = 0x05; many[n++] = 0x01;
		many[n++] = 0x09; many[n++] = 0x02;
		many[n++] = 0xa1; many[n++] = 0x01;
		for (int i = 1; i <= id; i++) {
			many[n++] = 0x85; many[n++] = (uint8_t)i;
			many[n++] = 0x75; many[n++] = 0x08;
			many[n++] = 0x95; many[n++] = 0x01;
			many[n++] = 0x81; many[n++] = 0x02;
		}
		many[n++] = 0xc0;
		ATF_CHECK_EQ_MSG(id == 63 ? 0 : EINVAL,
		    hid_release_check(many, n, &info), "%d IDs", id);
		if (id == 63)
			ATF_CHECK_EQ(63, info.ninput);
	}
}

/* A long item is skipped, as libusbhid skips it, and the rest read. */
ATF_TC_WITHOUT_HEAD(long_item);
ATF_TC_BODY(long_item, tc)
{
	uint8_t map[sizeof(MOUSE) + 7];
	struct hid_release_info info;
	/* A long item of three bytes, one of them a Report Count of 256. */
	const uint8_t lng[] = { 0xfe, 0x03, 0x00, 0x10, 0x96, 0x00, 0x01 };
	const uint8_t last[] = { 0xa5, 0x10, 0xf0, 0x01 };
	const uint8_t want[] = { 0xa0, 0x00, 0x00, 0x00 };
	uint8_t out[sizeof(last)];

	memcpy(map, lng, sizeof(lng));
	memcpy(map + sizeof(lng), MOUSE, sizeof(MOUSE));
	ATF_REQUIRE_EQ(0, hid_release_check(map, sizeof(map), &info));
	ATF_CHECK(hid_release_report(map, sizeof(map), &info, last,
	    sizeof(last), out));
	ATF_CHECK(memcmp(out, want, sizeof(out)) == 0);
}

/*
 * Random maps and reports, and real ones damaged at random: whatever
 * passes the check is used, and nothing may crash or reach outside the
 * report.  The seed is fixed so that a failure can be repeated.
 */
ATF_TC_WITHOUT_HEAD(random_maps);
ATF_TC_BODY(random_maps, tc)
{
	static const struct { const uint8_t *p; size_t len; } real[] = {
		{ MOUSE, sizeof(MOUSE) }, { KEYBOARD, sizeof(KEYBOARD) },
		{ GAMEPAD, sizeof(GAMEPAD) }, { TWO_IDS, sizeof(TWO_IDS) },
		{ KM_MOUSE, sizeof(KM_MOUSE) }, { K580, sizeof(K580) },
	};
	struct hid_release_info info;
	uint8_t map[512], last[64], out[64 + 1];
	size_t mlen, rlen, i;
	int round, passed;

	srandom(0x46334121);
	passed = 0;
	for (round = 0; round < 20000; round++) {
		if (round % 2 == 0) {
			mlen = 1 + (size_t)random() % sizeof(map);
			for (i = 0; i < mlen; i++)
				map[i] = (uint8_t)random();
		} else {
			i = (size_t)random() % nitems(real);
			mlen = real[i].len;
			memcpy(map, real[i].p, mlen);
			for (i = 0; i < 3; i++)
				map[(size_t)random() % mlen] =
				    (uint8_t)random();
		}
		(void)hid_abilities(map, mlen);
		if (hid_release_check(map, mlen, &info) != 0)
			continue;
		passed++;
		ATF_REQUIRE(info.ninput >= 0 &&
		    info.ninput <= HID_RELEASE_IDS_MAX);
		rlen = 1 + (size_t)random() % sizeof(last);
		for (i = 0; i < rlen; i++)
			last[i] = (uint8_t)random();
		if (info.ids && info.ninput > 0)
			last[0] = info.input[(size_t)random() % info.ninput];
		out[rlen] = 0x5a;	/* one past: must stay */
		(void)hid_release_report(map, mlen, &info, last, rlen, out);
		ATF_REQUIRE_EQ(0x5a, out[rlen]);
	}
	/* Most damaged real maps still pass, so the reports are used. */
	ATF_CHECK_MSG(passed > 1000, "%d passed", passed);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, mouse);
	ATF_TP_ADD_TC(tp, keyboard);
	ATF_TP_ADD_TC(tp, gamepad);
	ATF_TP_ADD_TC(tp, null_state);
	ATF_TP_ADD_TC(tp, two_ids);
	ATF_TP_ADD_TC(tp, km_mouse);
	ATF_TP_ADD_TC(tp, k580);
	ATF_TP_ADD_TC(tp, abilities);
	ATF_TP_ADD_TC(tp, short_report);
	ATF_TP_ADD_TC(tp, refused);
	ATF_TP_ADD_TC(tp, long_item);
	ATF_TP_ADD_TC(tp, random_maps);
	return (atf_no_error());
}
