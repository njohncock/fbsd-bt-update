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
 * Tests for the device file format of device_store.c: docs/store.md,
 * section 7, tests 1 and 2, and the strictness that test 2 relies on.
 */

#include <sys/param.h>

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <atf-c.h>

#include "device_store.h"

static char	text[DEVICE_STORE_FILE_MAX + 1];

/* Every field, and between name and alias every octet value */
static void
full_device(struct device_store_device *d)
{
	size_t i;

	memset(d, 0, sizeof(*d));
	memcpy(d->addr, "\x55\x44\x33\x22\x11\x00", 6);
	d->addr_type = DEVICE_STORE_ADDR_PUBLIC;
	d->transport = DEVICE_STORE_BOTH;
	d->last = DEVICE_STORE_CLASSIC;
	d->reconnect = 1;
	for (i = 0; i < DEVICE_STORE_NAME_MAX; i++) {
		d->name[i] = (uint8_t)i;
		d->alias[i] = (uint8_t)(i + 128);
	}
	d->name_len = d->alias_len = DEVICE_STORE_NAME_MAX;
	strcpy(d->kind, "mouse");
	strcpy(d->abilities, "pointer,keyboard,consumer-keys");
	d->have_hid = 1;
	d->hid_vendor = 0x046d;
	d->hid_product = 0xb023;
	d->hid_version = 0x0001;
	d->ltk.have = 1;
	for (i = 0; i < DEVICE_STORE_KEY_SIZE; i++) {
		d->ltk.key[i] = (uint8_t)(0xf0 + i);
		d->irk.key[i] = (uint8_t)(0x10 * i);
		d->link.key[i] = (uint8_t)(0xa0 ^ i);
	}
	d->ltk.size = 16;
	d->ltk.ediv = 0xbeef;
	memcpy(d->ltk.rand, "\x01\x23\x45\x67\x89\xab\xcd\xef", 8);
	d->irk.have = 1;
	d->link.have = 1;
	d->link.authenticated = 1;
	d->link.sc = 1;
}

/* An LE mouse with a static random address, paired with SC */
static void
le_device(struct device_store_device *d)
{

	memset(d, 0, sizeof(*d));
	memcpy(d->addr, "\x55\x44\x33\x22\x11\xc0", 6);
	d->addr_type = DEVICE_STORE_ADDR_RANDOM_STATIC;
	d->transport = DEVICE_STORE_LE;
	d->reconnect = 1;
	memcpy(d->name, "MX Example", 10);
	d->name_len = 10;
	strcpy(d->kind, "mouse");
	d->ltk.have = 1;
	memset(d->ltk.key, 0x9f, 7);
	d->ltk.size = 7;
	d->ltk.authenticated = 1;
	d->ltk.sc = 1;
}

/* Only the required lines */
static void
bare_device(struct device_store_device *d)
{

	memset(d, 0, sizeof(*d));
	memcpy(d->addr, "\x06\x05\x04\x03\x02\x01", 6);
	d->transport = DEVICE_STORE_CLASSIC;
}

static void
round_trip(const struct device_store_device *d)
{
	struct device_store_device back;
	char again[sizeof(text)];
	const char *why = NULL;
	int len, len2;

	len = device_store_format(d, text, sizeof(text));
	ATF_REQUIRE_MSG(len > 0, "format: %s", strerror(errno));
	memset(&back, 0, sizeof(back));
	ATF_REQUIRE_EQ_MSG(0, device_store_parse(text, len, &back, &why),
	    "%s", why);
	ATF_CHECK(memcmp(d, &back, sizeof(back)) == 0);
	len2 = device_store_format(&back, again, sizeof(again));
	ATF_REQUIRE_EQ(len, len2);
	ATF_CHECK(memcmp(text, again, len) == 0);
}

/* Test 1: every line written is read back the same */
ATF_TC_WITHOUT_HEAD(round_trip_all_lines);
ATF_TC_BODY(round_trip_all_lines, tc)
{
	struct device_store_device d;

	full_device(&d);
	round_trip(&d);
	le_device(&d);
	round_trip(&d);
	bare_device(&d);
	round_trip(&d);
}

/* The text itself, for the LE mouse: the format of store.md, section 2 */
ATF_TC_WITHOUT_HEAD(exact_text);
ATF_TC_BODY(exact_text, tc)
{
	static const char want[] =
	    "bluetooth-device 0\n"
	    "address c0:11:22:33:44:55 random-static\n"
	    "transport le\n"
	    "name MX%20Example\n"
	    "kind mouse\n"
	    "reconnect yes\n"
	    "key ltk 9f9f9f9f9f9f9f000000000000000000 size 7 "
	    "authenticated yes sc yes\n"
	    "end\n";
	struct device_store_device d;
	int len;

	le_device(&d);
	len = device_store_format(&d, text, sizeof(text));
	ATF_REQUIRE_EQ((int)strlen(want), len);
	ATF_CHECK(memcmp(want, text, len) == 0);

	/* Without SC, EDIV and Rand follow */
	full_device(&d);
	len = device_store_format(&d, text, sizeof(text));
	ATF_REQUIRE(len > 0);
	text[len] = '\0';
	ATF_CHECK(strstr(text, "\nkey ltk f0f1f2f3f4f5f6f7f8f9fafbfcfdfeff "
	    "size 16 authenticated no sc no ediv beef "
	    "rand 0123456789abcdef\n") != NULL);
	ATF_CHECK(strstr(text, "\naddress 00:11:22:33:44:55 public\n") !=
	    NULL);
	ATF_CHECK(strstr(text, "\nlast classic\n") != NULL);
	ATF_CHECK(strstr(text, "\nhid 046d b023 0001\n") != NULL);
	ATF_CHECK(strstr(text, "\nname %00%01") != NULL);
}

/* Test 2: cut off at every length, never half a device */
ATF_TC_WITHOUT_HEAD(cut_off_everywhere);
ATF_TC_BODY(cut_off_everywhere, tc)
{
	struct device_store_device d, out, before;
	int len, i;

	full_device(&d);
	len = device_store_format(&d, text, sizeof(text));
	ATF_REQUIRE(len > 0);
	memset(&before, 0xa5, sizeof(before));
	for (i = 0; i < len; i++) {
		out = before;
		ATF_CHECK_EQ_MSG(DEVICE_STORE_DAMAGED,
		    device_store_parse(text, i, &out, NULL), "length %d", i);
		ATF_CHECK(memcmp(&out, &before, sizeof(out)) == 0);
	}
	out = before;
	ATF_CHECK_EQ(0, device_store_parse(text, len, &out, NULL));
}

/* A small fixed generator, so that a failure can be repeated */
static uint32_t
next(uint32_t *s)
{

	*s ^= *s << 13;
	*s ^= *s >> 17;
	*s ^= *s << 5;
	return (*s);
}

/*
 * Test 2: random bytes, and valid files with one octet changed.  Each
 * either reads as a valid device or is damaged with nothing changed.
 */
ATF_TC_WITHOUT_HEAD(random_and_changed);
ATF_TC_BODY(random_and_changed, tc)
{
	static const char some[] = "abcdefklnorstuy0129:%-, \n";
	struct device_store_device d, out, before;
	char buf[DEVICE_STORE_FILE_MAX + 16], good[sizeof(text)];
	uint32_t seed = 0x2468ace1;
	int len, n, i, j, r, ok = 0;

	memset(&before, 0xa5, sizeof(before));
	for (i = 0; i < 20000; i++) {
		n = next(&seed) % sizeof(buf);
		for (j = 0; j < n; j++)
			buf[j] = i % 2 ? (char)next(&seed) :
			    some[next(&seed) % (sizeof(some) - 1)];
		out = before;
		r = device_store_parse(buf, n, &out, NULL);
		ATF_CHECK(r == DEVICE_STORE_DAMAGED);
		ATF_CHECK(memcmp(&out, &before, sizeof(out)) == 0);
	}

	full_device(&d);
	len = device_store_format(&d, good, sizeof(good));
	ATF_REQUIRE(len > 0);
	for (i = 0; i < len; i++) {
		for (j = 0; j < 8; j++) {
			memcpy(buf, good, len);
			buf[i] = j < 4 ?
			    some[next(&seed) % (sizeof(some) - 1)] :
			    (char)next(&seed);
			out = before;
			r = device_store_parse(buf, len, &out, NULL);
			if (r == 0) {
				ok++;
				ATF_CHECK(device_store_valid(&out, NULL) == 0);
				ATF_CHECK(device_store_format(&out, text,
				    sizeof(text)) > 0);
			} else {
				ATF_CHECK(r == DEVICE_STORE_DAMAGED ||
				    r == DEVICE_STORE_NEWER);
				ATF_CHECK(memcmp(&out, &before,
				    sizeof(out)) == 0);
			}
		}
	}
	/* Some changes are still valid files, such as another name. */
	ATF_CHECK(ok > 0);
}

/* Files this version would not write */
ATF_TC_WITHOUT_HEAD(refused_files);
ATF_TC_BODY(refused_files, tc)
{
#define	HEAD	"bluetooth-device 0\n"
#define	ADDR	"address c0:11:22:33:44:55 random-static\n"
#define	BASE	HEAD ADDR "transport le\nreconnect yes\n"
#define	LTK	"key ltk 00112233445566778899aabbccddeeff "
	static const struct {
		const char	*what;
		const char	*file;
	} bad[] = {
		{ "empty", "" },
		{ "no end", BASE },
		{ "no newline after end", BASE "end" },
		{ "data after end", BASE "end\nx\n" },
		{ "empty line after end", BASE "end\n\n" },
		{ "no address", HEAD "transport le\nreconnect yes\nend\n" },
		{ "no transport", HEAD ADDR "reconnect yes\nend\n" },
		{ "no reconnect", HEAD ADDR "transport le\nend\n" },
		{ "first line not first", ADDR HEAD "transport le\n"
		    "reconnect yes\nend\n" },
		{ "repeated line", BASE "kind mouse\nkind mouse\nend\n" },
		{ "unknown line", BASE "colour blue\nend\n" },
		{ "empty line", BASE "\nend\n" },
		{ "CR", HEAD ADDR "transport le\r\nreconnect yes\nend\n" },
		{ "trailing space", BASE "kind mouse \nend\n" },
		{ "double space", BASE "kind  mouse\nend\n" },
		{ "tab", BASE "kind\tmouse\nend\n" },
		{ "NUL", BASE "kind m\0use\nend\n" },
		{ "version 00", "bluetooth-device 00\n" ADDR "transport le\n"
		    "reconnect yes\nend\n" },
		{ "version -1", "bluetooth-device -1\nend\n" },
		{ "upper-case address", HEAD "address C0:11:22:33:44:55 "
		    "random-static\ntransport le\nreconnect yes\nend\n" },
		{ "short address", HEAD "address c0:11:22:33:44 "
		    "random-static\ntransport le\nreconnect yes\nend\n" },
		{ "address dashes", HEAD "address c0-11-22-33-44-55 "
		    "random-static\ntransport le\nreconnect yes\nend\n" },
		{ "random but not static", HEAD "address 40:11:22:33:44:55 "
		    "random-static\ntransport le\nreconnect yes\nend\n" },
		{ "static, all ones", HEAD "address ff:ff:ff:ff:ff:ff "
		    "random-static\ntransport le\nreconnect yes\nend\n" },
		{ "static, all zeros", HEAD "address c0:00:00:00:00:00 "
		    "random-static\ntransport le\nreconnect yes\nend\n" },
		{ "Classic with random address", HEAD ADDR
		    "transport classic\nreconnect yes\nend\n" },
		{ "unknown address type", HEAD "address c0:11:22:33:44:55 "
		    "random\ntransport le\nreconnect yes\nend\n" },
		{ "last without both", BASE "last le\nend\n" },
		{ "last both", HEAD "address 00:11:22:33:44:55 public\n"
		    "transport both\nlast both\nreconnect yes\nend\n" },
		{ "reconnect maybe", HEAD ADDR "transport le\n"
		    "reconnect maybe\nend\n" },
		{ "name plain space", BASE "name a b\nend\n" },
		{ "name, letter escaped", BASE "name %41\nend\n" },
		{ "name, upper-case escape", BASE "name %2F\nend\n" },
		{ "name, short escape", BASE "name a%2\nend\n" },
		{ "name, odd byte", BASE "name a/b\nend\n" },
		{ "name too long", NULL },
		{ "kind upper case", BASE "kind Mouse\nend\n" },
		{ "kind two words", BASE "kind mouse pad\nend\n" },
		{ "abilities empty word", BASE "abilities pointer,,keys\n"
		    "end\n" },
		{ "abilities trailing comma", BASE "abilities pointer,\n"
		    "end\n" },
		{ "hid short", BASE "hid 046d b023\nend\n" },
		{ "hid upper case", BASE "hid 046D b023 0001\nend\n" },
		{ "ltk without size", BASE LTK "authenticated no sc yes\n"
		    "end\n" },
		{ "ltk without strength", BASE LTK "size 16\nend\n" },
		{ "ltk size 6", BASE LTK "size 6 authenticated no sc yes\n"
		    "end\n" },
		{ "ltk size 17", BASE LTK "size 17 authenticated no sc yes\n"
		    "end\n" },
		{ "ltk size 07", BASE LTK "size 07 authenticated no sc yes\n"
		    "end\n" },
		{ "ltk sc with ediv", BASE LTK "size 16 authenticated no "
		    "sc yes ediv beef rand 0123456789abcdef\nend\n" },
		{ "ltk legacy without ediv", BASE LTK "size 16 authenticated "
		    "no sc no\nend\n" },
		{ "ltk short key", BASE "key ltk 0011 size 16 authenticated "
		    "no sc yes\nend\n" },
		{ "ltk words swapped", BASE LTK "authenticated no size 16 "
		    "sc yes\nend\n" },
		{ "two ltk", BASE LTK "size 16 authenticated no sc yes\n"
		    LTK "size 16 authenticated no sc yes\nend\n" },
		{ "LE key on Classic", HEAD "address 00:11:22:33:44:55 public\n"
		    "transport classic\nreconnect no\nkey irk "
		    "00112233445566778899aabbccddeeff\nend\n" },
		{ "link key on LE", BASE "key link "
		    "00112233445566778899aabbccddeeff authenticated no sc no\n"
		    "end\n" },
		{ "csrk", BASE "key csrk 00112233445566778899aabbccddeeff\n"
		    "end\n" },
		{ "key without type", BASE "key\nend\n" },
	};
	struct device_store_device out, before;
	char longname[DEVICE_STORE_FILE_MAX];
	const char *f;
	size_t i, n;

	memset(&before, 0xa5, sizeof(before));
	for (i = 0; i < nitems(bad); i++) {
		f = bad[i].file;
		if (f == NULL) {
			/* 249 octets */
			n = snprintf(longname, sizeof(longname), "%sname ",
			    BASE);
			memset(longname + n, 'x', 249);
			strcpy(longname + n + 249, "\nend\n");
			f = longname;
		}
		/* "NUL" holds a NUL: its length is the array's. */
		n = strcmp(bad[i].what, "NUL") == 0 ?
		    sizeof(BASE "kind m\0use\nend\n") - 1 : strlen(f);
		out = before;
		ATF_CHECK_EQ_MSG(DEVICE_STORE_DAMAGED,
		    device_store_parse(f, n, &out, NULL), "%s", bad[i].what);
		ATF_CHECK_MSG(memcmp(&out, &before, sizeof(out)) == 0, "%s",
		    bad[i].what);
	}
	/* The base itself is good, and a name of 248 octets too */
	ATF_CHECK_EQ(0, device_store_parse(BASE "end\n",
	    strlen(BASE "end\n"), &out, NULL));
	n = snprintf(longname, sizeof(longname), "%sname ", BASE);
	memset(longname + n, 'x', 248);
	strcpy(longname + n + 248, "\nend\n");
	ATF_CHECK_EQ(0, device_store_parse(longname, strlen(longname), &out,
	    NULL));
	ATF_CHECK_EQ(248, out.name_len);
	/* Longer than the limit, even if well formed */
	memset(text, 0, sizeof(text));
	ATF_CHECK_EQ(DEVICE_STORE_DAMAGED, device_store_parse(text,
	    DEVICE_STORE_FILE_MAX + 1, &out, NULL));
}

/* A newer version is told apart from damage, and left unread */
ATF_TC_WITHOUT_HEAD(newer_version);
ATF_TC_BODY(newer_version, tc)
{
	static const char f[] = "bluetooth-device 1\nwhatever comes\n";
	struct device_store_device out, before;
	const char *why = NULL;

	memset(&before, 0xa5, sizeof(before));
	out = before;
	ATF_CHECK_EQ(DEVICE_STORE_NEWER, device_store_parse(f, strlen(f),
	    &out, &why));
	ATF_CHECK(why != NULL);
	ATF_CHECK(memcmp(&out, &before, sizeof(out)) == 0);
}

/* What could not be read back is not written */
ATF_TC_WITHOUT_HEAD(format_refuses);
ATF_TC_BODY(format_refuses, tc)
{
	struct device_store_device d;
	int len, n;

#define	REFUSED(change) do {						\
	le_device(&d);							\
	change;								\
	errno = 0;							\
	ATF_CHECK_EQ_MSG(-1, device_store_format(&d, text, sizeof(text)),\
	    "%s", #change);						\
	ATF_CHECK_EQ(EINVAL, errno);					\
} while (0)
	REFUSED(d.addr[5] = 0x40);
	REFUSED(d.addr_type = 2);
	REFUSED(d.transport = DEVICE_STORE_BOTH);	/* random address */
	REFUSED(d.transport = 0);
	REFUSED(d.last = DEVICE_STORE_LE);
	REFUSED(d.reconnect = 2);
	REFUSED(d.name_len = DEVICE_STORE_NAME_MAX + 1);
	REFUSED(strcpy(d.kind, "Mouse"));
	REFUSED(strcpy(d.abilities, ",pointer"));
	REFUSED(memset(d.kind, 'a', sizeof(d.kind)));
	REFUSED(d.ltk.size = 6);
	REFUSED(d.ltk.size = 17);
	REFUSED(d.ltk.ediv = 1);			/* with SC */
	REFUSED(d.ltk.rand[7] = 1);
	REFUSED(d.ltk.sc = 2);
	REFUSED(d.link.have = 1);			/* LE only */
	REFUSED(d.have_hid = 2);

	/* Too small a buffer, at every size */
	le_device(&d);
	len = device_store_format(&d, text, sizeof(text));
	ATF_REQUIRE(len > 0);
	for (n = 0; n <= len; n++) {
		errno = 0;
		ATF_CHECK_EQ(-1, device_store_format(&d, text, n));
		ATF_CHECK_EQ(ENOSPC, errno);
	}
	ATF_CHECK_EQ(len, device_store_format(&d, text, len + 1));
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, round_trip_all_lines);
	ATF_TP_ADD_TC(tp, exact_text);
	ATF_TP_ADD_TC(tp, cut_off_everywhere);
	ATF_TP_ADD_TC(tp, random_and_changed);
	ATF_TP_ADD_TC(tp, refused_files);
	ATF_TP_ADD_TC(tp, newer_version);
	ATF_TP_ADD_TC(tp, format_refuses);

	return (atf_no_error());
}
