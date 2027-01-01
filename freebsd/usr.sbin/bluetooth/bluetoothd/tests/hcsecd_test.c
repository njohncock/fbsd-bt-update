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
 * hcsecd's files, as hcsecd_import.c reads them for task G12 (PROVENANCE
 * K595).  Invented addresses and keys only.
 */

#include <atf-c.h>
#include <stdio.h>
#include <string.h>

#include "hcsecd_import.h"

static struct hcsecd_result R;

static void
parse(const char *conf, const char *keys)
{
	hcsecd_parse(conf, conf == NULL ? 0 : strlen(conf), keys,
	    keys == NULL ? 0 : strlen(keys), &R);
}

static const struct hcsecd_entry *
entry(uint8_t last)
{
	size_t i;

	for (i = 0; i < R.n; i++)
		if (R.e[i].addr[0] == last && R.e[i].addr[5] == 0x00)
			return (&R.e[i]);
	return (NULL);
}

static const char GOOD[] =
    "# a comment\n"
    "device {\n"
    "\tbdaddr\t00:11:22:33:44:01;\n"
    "\tname\t\"Speaker \"two\"\";\n"
    "\tkey\t0x000102030405060708090a0b0c0d0e0f;\n"
    "\tpin\tnopin;\n"
    "}\n"
    "device { bdaddr 00:11:22:33:44:02; name \"PIN\";\nkey nokey;\n"
    "pin \"0000\"; }\n"
    "device { bdaddr 00:11:22:33:44:03; key 0x0011; }\n"
    "device { bdaddr 00:11:22:33:44:01; name \"Second\"; }\n"
    "device { name \"No address\"; }\n";

ATF_TC_WITHOUT_HEAD(good);
ATF_TC_BODY(good, tc)
{
	const struct hcsecd_entry *e;
	int i;

	parse(GOOD, NULL);
	ATF_CHECK(!R.conf_bad);
	ATF_REQUIRE_EQ(3, (int)R.n);
	ATF_CHECK_EQ(1, (int)R.dup);
	ATF_CHECK_EQ(1, (int)R.no_addr);
	ATF_CHECK_EQ(1, (int)R.bad_key);
	ATF_REQUIRE((e = entry(0x01)) != NULL);
	ATF_CHECK(e->addr[1] == 0x44 && e->addr[5] == 0x00);	/* LSB first */
	/* To the last quote on the line, as hcsecd's lexer. */
	ATF_CHECK_EQ(13, (int)e->name_len);
	ATF_CHECK(memcmp(e->name, "Speaker \"two\"", 13) == 0);
	ATF_CHECK(e->has_key && !e->has_pin);
	for (i = 0; i < 16; i++)
		ATF_CHECK_EQ(i, e->key[i]);
	ATF_REQUIRE((e = entry(0x02)) != NULL);
	ATF_CHECK(!e->has_key && e->has_pin);
	ATF_REQUIRE((e = entry(0x03)) != NULL);
	ATF_CHECK(!e->has_key);			/* two octets: not a key */
	/* Two strings on one line are one, as in hcsecd itself. */
	parse("device { bdaddr 00:11:22:33:44:04; name \"N\"; pin \"0\"; }\n",
	    NULL);
	ATF_REQUIRE((e = entry(0x04)) != NULL);
	ATF_CHECK(!e->has_pin);
	ATF_CHECK_EQ(10, (int)e->name_len);	/* N"; pin "0 */
}

/*
 * FreeBSD's shipped hcsecd.conf (PROVENANCE K599): its entry with a key
 * is an example, not a pairing; the same key at another address, or
 * another key at that address, is not.
 */
ATF_TC_WITHOUT_HEAD(shipped);
ATF_TC_BODY(shipped, tc)
{
	static const char conf[] =
	    "device {\n\tbdaddr\t00:00:00:00:00:00;\n\tname\t\"Default entry\";"
	    "\n\tkey\tnokey;\n\tpin\tnopin;\n}\n"
	    "device {\n\tbdaddr\t00:01:02:03:04:05;\n\tname\t\"Dummy\";\n"
	    "\tkey\tnokey;\n\tpin\t\"0000\";\n}\n"
	    "device {\n\tbdaddr\t00:11:22:33:44:55;\n\tname\t\"Dummy\";\n"
	    "\tkey\t0x00112233445566778899aabbccddeeff; # 16 bytes key (hex "
	    "string)\n\tpin\tnopin;\n}\n";
	const struct hcsecd_entry *e;

	parse(conf, NULL);
	ATF_CHECK(!R.conf_bad);
	ATF_CHECK_EQ(1, (int)R.no_addr);
	ATF_CHECK_EQ(1, (int)R.example);
	ATF_REQUIRE_EQ(1, (int)R.n);
	ATF_CHECK(!R.e[0].has_key && R.e[0].has_pin);	/* 00:01:02:03:04:05 */
	parse("device { bdaddr 00:11:22:33:44:56;\n"
	    "key 0x00112233445566778899aabbccddeeff; }\n"
	    "device { bdaddr 00:11:22:33:44:55;\n"
	    "key 0x00112233445566778899aabbccddeefe; }\n", NULL);
	ATF_CHECK_EQ(0, (int)R.example);
	ATF_REQUIRE_EQ(2, (int)R.n);
	ATF_REQUIRE((e = entry(0x56)) != NULL);
	ATF_CHECK(e->has_key);
	ATF_REQUIRE((e = entry(0x55)) != NULL);
	ATF_CHECK(e->has_key);
}

/* The key file: replaces a key, gives one, and only to known entries. */
ATF_TC_WITHOUT_HEAD(keys);
ATF_TC_BODY(keys, tc)
{
	const struct hcsecd_entry *e;

	parse(GOOD,
	    "# comment\n"
	    "00:11:22:33:44:01 ffffffffffffffffffffffffffffffff\n"
	    "00:11:22:33:44:02 10111213141516171819202122232425\n"
	    "00:11:22:33:44:09 10111213141516171819202122232425\n"
	    "00:11:22:33:44:03 1011\n"
	    "00:11:22:33:44:03  10111213141516171819202122232425\n"
	    "junk\n"
	    "\n"
	    "00:11:22:33:44:03 1011121314151617181920212223242z");
	ATF_REQUIRE((e = entry(0x01)) != NULL);
	ATF_CHECK(e->has_key && e->key[0] == 0xff && e->key[15] == 0xff);
	ATF_REQUIRE((e = entry(0x02)) != NULL);
	ATF_CHECK(e->has_key && e->key[0] == 0x10 && e->key[15] == 0x25);
	ATF_REQUIRE((e = entry(0x03)) != NULL);
	ATF_CHECK(!e->has_key);
	ATF_CHECK_EQ(1, (int)R.keys_unknown);
	ATF_CHECK_EQ(4, (int)R.keys_bad);
	/* A key file without a configuration gives nothing. */
	parse(NULL, "00:11:22:33:44:01 ffffffffffffffffffffffffffffffff\n");
	ATF_CHECK_EQ(0, (int)R.n);
	ATF_CHECK_EQ(1, (int)R.keys_unknown);
}

/* What hcsecd would refuse, and what this refuses where hcsecd skips. */
ATF_TC_WITHOUT_HEAD(refused);
ATF_TC_BODY(refused, tc)
{
	static const char *bad[] = {
		"device { }\n",				/* no option */
		"device { bdaddr 00:11:22:33:44:01 }\n",	/* no ';' */
		"device { bdaddr 00:11:22:33:44:0; }\n",
		"device { name Speaker; }\n",		/* unquoted */
		"device { name \"\"; }\n",		/* \".+\" */
		"device { name \"a\nb\"; }\n",		/* across lines */
		"device { key 0x1; }\n",
		"device { key 0x; }\n",
		"device { pin 0000; }\n",
		"devices { }\n",
		"device { bdaddr 00:11:22:33:44:01; } x\n",
		"device { bdaddr 00:11:22:33:44:01;",	/* cut off */
		"{ bdaddr 00:11:22:33:44:01; }\n",
	};
	size_t i;

	for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
		parse(bad[i], "00:11:22:33:44:01 "
		    "ffffffffffffffffffffffffffffffff\n");
		ATF_CHECK_MSG(R.conf_bad && R.n == 0 && R.keys_unknown == 0,
		    "%zu: not refused", i);
	}
	parse("", NULL);
	ATF_CHECK(!R.conf_bad && R.n == 0);
	parse("  # only a comment\n", NULL);
	ATF_CHECK(!R.conf_bad && R.n == 0);
}

/* Cut off at every length: refused, or only whole entries. */
ATF_TC_WITHOUT_HEAD(cut);
ATF_TC_BODY(cut, tc)
{
	size_t len;

	for (len = 0; len <= strlen(GOOD); len++) {
		hcsecd_parse(GOOD, len, NULL, 0, &R);
		ATF_CHECK(R.n <= 3);
		if (R.conf_bad)
			ATF_CHECK_EQ(0, (int)R.n);
	}
}

/* More than HCSECD_MAX entries: the rest counted. */
ATF_TC_WITHOUT_HEAD(many);
ATF_TC_BODY(many, tc)
{
	static char conf[HCSECD_MAX * 64 + 1024];
	size_t at = 0;
	int i;

	for (i = 0; i < HCSECD_MAX + 3; i++)
		at += (size_t)snprintf(conf + at, sizeof(conf) - at,
		    "device { bdaddr 00:11:22:33:%02x:%02x; }\n", i >> 8,
		    i & 0xff);
	parse(conf, NULL);
	ATF_CHECK(!R.conf_bad);
	ATF_CHECK_EQ(HCSECD_MAX, (int)R.n);
	ATF_CHECK_EQ(3, (int)R.too_many);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, good);
	ATF_TP_ADD_TC(tp, keys);
	ATF_TP_ADD_TC(tp, shipped);
	ATF_TP_ADD_TC(tp, refused);
	ATF_TP_ADD_TC(tp, cut);
	ATF_TP_ADD_TC(tp, many);
	return (atf_no_error());
}
