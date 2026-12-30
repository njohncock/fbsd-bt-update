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
 * Tests for device_store.c, docs/store.md section 7: the file format
 * (tests 1 and 2, and the strictness that test 2 relies on), and saving
 * and forgetting (tests 3 and 4), reading a directory (test 5), and all
 * of it in capability mode (test 6).  Built with DEVICE_STORE_TESTING.
 */

#include <sys/param.h>
#include <sys/capsicum.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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

/* --- Saving and forgetting --- */

/* A fresh directory in the test's own working directory */
static int
fresh_dir(void)
{
	char path[] = "store.XXXXXX";
	int fd;

	ATF_REQUIRE(mkdtemp(path) != NULL);
	ATF_REQUIRE((fd = open(path, O_RDONLY | O_DIRECTORY)) >= 0);
	return (fd);
}

/* A file's contents, or -1 if it does not exist */
static int
read_file(int dirfd, const char *name, char *buf, size_t size)
{
	ssize_t n;
	int fd;

	if ((fd = openat(dirfd, name, O_RDONLY)) < 0) {
		ATF_REQUIRE_EQ(ENOENT, errno);
		return (-1);
	}
	n = read(fd, buf, size);
	ATF_REQUIRE(n >= 0);
	close(fd);
	return ((int)n);
}

static int
exists(int dirfd, const char *name)
{
	struct stat st;

	return (fstatat(dirfd, name, &st, AT_SYMLINK_NOFOLLOW) == 0);
}

static int
same_text(int dirfd, const char *name, const struct device_store_device *d)
{
	char want[sizeof(text)], got[sizeof(text)];
	int wlen, glen;

	wlen = device_store_format(d, want, sizeof(want));
	ATF_REQUIRE(wlen > 0);
	glen = read_file(dirfd, name, got, sizeof(got));
	return (glen == wlen && memcmp(want, got, wlen) == 0);
}

ATF_TC_WITHOUT_HEAD(ids_and_names);
ATF_TC_BODY(ids_and_names, tc)
{
	uint8_t a[DEVICE_STORE_ID_SIZE], b[DEVICE_STORE_ID_SIZE];
	char name[DEVICE_STORE_NAME_SIZE];
	int i;

	device_store_new_id(a);
	device_store_new_id(b);
	ATF_CHECK(memcmp(a, b, sizeof(a)) != 0);
	for (i = 0; i < DEVICE_STORE_ID_SIZE; i++)
		a[i] = (uint8_t)(0x0f * i);
	device_store_file(a, ".device.tmp", name);
	ATF_CHECK_STREQ("000f1e2d3c4b5a69788796a5b4c3d2e1.device.tmp", name);
	device_store_file(a, ".cache", name);
	ATF_CHECK_STREQ("000f1e2d3c4b5a69788796a5b4c3d2e1.cache", name);
}

ATF_TC_WITHOUT_HEAD(save_and_replace);
ATF_TC_BODY(save_and_replace, tc)
{
	struct device_store_device d, back;
	char name[DEVICE_STORE_NAME_SIZE], tmp[DEVICE_STORE_NAME_SIZE];
	char buf[sizeof(text)];
	struct stat st;
	int dirfd, len;

	dirfd = fresh_dir();
	le_device(&d);
	device_store_new_id(d.id);
	device_store_file(d.id, ".device", name);
	device_store_file(d.id, ".device.tmp", tmp);
	ATF_REQUIRE_EQ(0, device_store_save(dirfd, &d));
	ATF_CHECK(same_text(dirfd, name, &d));
	ATF_CHECK(!exists(dirfd, tmp));
	/* Closed to everyone else (store.md, section 1) */
	ATF_REQUIRE_EQ(0, fstatat(dirfd, name, &st, 0));
	ATF_CHECK_EQ(0600, st.st_mode & 07777);
	ATF_CHECK(S_ISREG(st.st_mode));

	/* Replaced, and read back the same */
	memcpy(d.alias, "Desk", 4);
	d.alias_len = 4;
	ATF_REQUIRE_EQ(0, device_store_save(dirfd, &d));
	ATF_CHECK(same_text(dirfd, name, &d));
	len = read_file(dirfd, name, buf, sizeof(buf));
	memset(&back, 0, sizeof(back));
	memcpy(back.id, d.id, sizeof(back.id));
	ATF_REQUIRE_EQ(0, device_store_parse(buf, len, &back, NULL));
	ATF_CHECK(memcmp(&d, &back, sizeof(d)) == 0);
	close(dirfd);
}

/* Nothing is written for a device that could not be read back */
ATF_TC_WITHOUT_HEAD(save_refuses_invalid);
ATF_TC_BODY(save_refuses_invalid, tc)
{
	struct device_store_device d;
	char name[DEVICE_STORE_NAME_SIZE], tmp[DEVICE_STORE_NAME_SIZE];
	int dirfd;

	dirfd = fresh_dir();
	le_device(&d);
	d.ltk.size = 3;
	errno = 0;
	ATF_CHECK_EQ(-1, device_store_save(dirfd, &d));
	ATF_CHECK_EQ(EINVAL, errno);
	device_store_file(d.id, ".device", name);
	device_store_file(d.id, ".device.tmp", tmp);
	ATF_CHECK(!exists(dirfd, name));
	ATF_CHECK(!exists(dirfd, tmp));
	close(dirfd);
}

static int	stop_at;

static void
stop_here(int step)
{

	if (step == stop_at)
		_exit(0);
}

/* Save in a child that stops at the given step, as a crash would. */
static void
save_stopped(int dirfd, const struct device_store_device *d, int step)
{
	pid_t pid;
	int status;

	ATF_REQUIRE((pid = fork()) >= 0);
	if (pid == 0) {
		stop_at = step;
		device_store_step = stop_here;
		device_store_save(dirfd, d);
		_exit(1);
	}
	ATF_REQUIRE_EQ(pid, waitpid(pid, &status, 0));
	ATF_REQUIRE_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "step %d not reached", step);
}

/*
 * Test 3: stopping at each step of store.md section 3 leaves the old or
 * the new file under the name, never anything else.  The process stops;
 * a power cut, which the flushes are for, cannot be made here.
 */
ATF_TC_WITHOUT_HEAD(stop_at_each_step);
ATF_TC_BODY(stop_at_each_step, tc)
{
	struct device_store_device old, new;
	char name[DEVICE_STORE_NAME_SIZE], tmp[DEVICE_STORE_NAME_SIZE];
	int dirfd, step;

	dirfd = fresh_dir();
	le_device(&old);
	device_store_new_id(old.id);
	new = old;
	memcpy(new.alias, "New", 3);
	new.alias_len = 3;
	device_store_file(old.id, ".device", name);
	device_store_file(old.id, ".device.tmp", tmp);

	for (step = 1; step <= 6; step++) {
		ATF_REQUIRE_EQ(0, device_store_save(dirfd, &old));
		save_stopped(dirfd, &new, step);
		/* Up to the rename the old file; from it on the new one */
		if (step <= 4)
			ATF_CHECK_MSG(same_text(dirfd, name, &old),
			    "step %d", step);
		else
			ATF_CHECK_MSG(same_text(dirfd, name, &new),
			    "step %d", step);
		/* A left-over temporary file is for reading to delete */
		unlinkat(dirfd, tmp, 0);
	}

	/* With no file before: none, or the new one */
	for (step = 1; step <= 6; step++) {
		ATF_REQUIRE_EQ(0, device_store_forget(dirfd, old.id));
		save_stopped(dirfd, &new, step);
		if (step <= 4)
			ATF_CHECK_MSG(!exists(dirfd, name), "step %d", step);
		else
			ATF_CHECK_MSG(same_text(dirfd, name, &new),
			    "step %d", step);
	}
	close(dirfd);
}

/*
 * Test 4: a full disk.  A file size limit makes the write fail with
 * EFBIG, by the same path a full disk takes with ENOSPC: the old file
 * stays, no temporary file is left, and the caller is told.
 */
ATF_TC_WITHOUT_HEAD(disk_full);
ATF_TC_BODY(disk_full, tc)
{
	struct device_store_device old, new;
	char name[DEVICE_STORE_NAME_SIZE], tmp[DEVICE_STORE_NAME_SIZE];
	struct rlimit rl;
	pid_t pid;
	int dirfd, status, limit;

	dirfd = fresh_dir();
	full_device(&old);
	device_store_new_id(old.id);
	new = old;
	new.reconnect = 0;
	device_store_file(old.id, ".device", name);
	device_store_file(old.id, ".device.tmp", tmp);
	ATF_REQUIRE_EQ(0, device_store_save(dirfd, &old));

	/* Room for nothing, for part of the first write, and the second */
	for (limit = 0; limit <= 1200; limit += 600) {
		ATF_REQUIRE((pid = fork()) >= 0);
		if (pid == 0) {
			signal(SIGXFSZ, SIG_IGN);
			rl.rlim_cur = rl.rlim_max = limit;
			if (setrlimit(RLIMIT_FSIZE, &rl) != 0)
				_exit(2);
			errno = 0;
			if (device_store_save(dirfd, &new) != -1)
				_exit(3);
			_exit(errno == EFBIG ? 0 : 4);
		}
		ATF_REQUIRE_EQ(pid, waitpid(pid, &status, 0));
		ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
		    "limit %d: status %d", limit, status);
		ATF_CHECK_MSG(same_text(dirfd, name, &old), "limit %d", limit);
		ATF_CHECK_MSG(!exists(dirfd, tmp), "limit %d", limit);
	}
	close(dirfd);
}

/* A failed rename keeps the old state and removes the temporary file */
ATF_TC_WITHOUT_HEAD(save_fails_cleanly);
ATF_TC_BODY(save_fails_cleanly, tc)
{
	struct device_store_device d;
	char name[DEVICE_STORE_NAME_SIZE], tmp[DEVICE_STORE_NAME_SIZE];
	char inside[DEVICE_STORE_NAME_SIZE + 8];
	int dirfd;

	dirfd = fresh_dir();
	le_device(&d);
	device_store_new_id(d.id);
	device_store_file(d.id, ".device", name);
	device_store_file(d.id, ".device.tmp", tmp);

	/* The name is a directory that is not empty */
	ATF_REQUIRE_EQ(0, mkdirat(dirfd, name, 0700));
	snprintf(inside, sizeof(inside), "%s/x", name);
	ATF_REQUIRE(openat(dirfd, inside, O_WRONLY | O_CREAT, 0600) >= 0);
	ATF_CHECK_EQ(-1, device_store_save(dirfd, &d));
	ATF_CHECK(errno != 0);
	ATF_CHECK(!exists(dirfd, tmp));
	ATF_CHECK(exists(dirfd, inside));

	/* A link planted at the temporary name is not followed */
	ATF_REQUIRE_EQ(0, unlinkat(dirfd, inside, 0));
	ATF_REQUIRE_EQ(0, unlinkat(dirfd, name, AT_REMOVEDIR));
	ATF_REQUIRE_EQ(0, symlinkat("elsewhere", dirfd, tmp));
	ATF_CHECK_EQ(-1, device_store_save(dirfd, &d));
	ATF_CHECK(!exists(dirfd, "elsewhere"));
	ATF_CHECK(!exists(dirfd, name));
	close(dirfd);
}

ATF_TC_WITHOUT_HEAD(forget);
ATF_TC_BODY(forget, tc)
{
	struct device_store_device a, b;
	char name[DEVICE_STORE_NAME_SIZE];
	int dirfd, fd;

	dirfd = fresh_dir();
	le_device(&a);
	device_store_new_id(a.id);
	bare_device(&b);
	device_store_new_id(b.id);
	ATF_REQUIRE_EQ(0, device_store_save(dirfd, &a));
	ATF_REQUIRE_EQ(0, device_store_save(dirfd, &b));
	device_store_file(a.id, ".cache", name);
	ATF_REQUIRE((fd = openat(dirfd, name, O_WRONLY | O_CREAT,
	    0600)) >= 0);
	close(fd);
	device_store_file(a.id, ".device.tmp", name);
	ATF_REQUIRE((fd = openat(dirfd, name, O_WRONLY | O_CREAT,
	    0600)) >= 0);
	close(fd);

	ATF_CHECK_EQ(0, device_store_forget(dirfd, a.id));
	device_store_file(a.id, ".device", name);
	ATF_CHECK(!exists(dirfd, name));
	device_store_file(a.id, ".cache", name);
	ATF_CHECK(!exists(dirfd, name));
	device_store_file(a.id, ".device.tmp", name);
	ATF_CHECK(!exists(dirfd, name));
	device_store_file(b.id, ".device", name);
	ATF_CHECK(same_text(dirfd, name, &b));
	/* Succeeds when nothing is there (store.md, section 6) */
	ATF_CHECK_EQ(0, device_store_forget(dirfd, a.id));
	close(dirfd);
}

/* --- Reading a directory (test 5) --- */

static struct {
	int		nfound;
	uint8_t		found[DEVICE_STORE_DEVICES_MAX + 8]
			    [DEVICE_STORE_ID_SIZE];
	int		nlog;
	char		log[64][DEVICE_STORE_NAME_SIZE + 8];
	char		why[64][64];
} L;

static void
on_found(void *arg __unused, const struct device_store_device *d)
{

	if (L.nfound < (int)nitems(L.found))
		memcpy(L.found[L.nfound], d->id, DEVICE_STORE_ID_SIZE);
	L.nfound++;
}

static void
on_log(void *arg __unused, const char *file, const char *what)
{

	if (L.nlog < (int)nitems(L.log)) {
		strlcpy(L.log[L.nlog], file, sizeof(L.log[0]));
		strlcpy(L.why[L.nlog], what, sizeof(L.why[0]));
	}
	L.nlog++;
}

static int
load(int dirfd, uid_t uid)
{
	int n;

	memset(&L, 0, sizeof(L));
	n = device_store_load(dirfd, uid, on_found, on_log, NULL);
	ATF_REQUIRE_MSG(n >= 0, "load: %s", strerror(errno));
	ATF_REQUIRE_EQ(n, L.nfound);
	return (n);
}

static int
found(const uint8_t id[DEVICE_STORE_ID_SIZE])
{
	int i;

	for (i = 0; i < L.nfound && i < (int)nitems(L.found); i++)
		if (memcmp(L.found[i], id, DEVICE_STORE_ID_SIZE) == 0)
			return (1);
	return (0);
}

static int
logged(const char *file)
{
	int i;

	for (i = 0; i < L.nlog && i < (int)nitems(L.log); i++)
		if (strcmp(L.log[i], file) == 0)
			return (1);
	return (0);
}

/* A saved device with a fresh ID, and its file's name */
static void
saved(int dirfd, struct device_store_device *d, char *name)
{

	device_store_new_id(d->id);
	ATF_REQUIRE_EQ(0, device_store_save(dirfd, d));
	device_store_file(d->id, ".device", name);
}

static void
put_file(int dirfd, const char *name, const char *data, size_t len,
    mode_t mode)
{
	int fd;

	ATF_REQUIRE((fd = openat(dirfd, name, O_WRONLY | O_CREAT | O_TRUNC,
	    mode)) >= 0);
	ATF_REQUIRE_EQ((ssize_t)len, write(fd, data, len));
	ATF_REQUIRE_EQ(0, fchmod(fd, mode));
	close(fd);
}

ATF_TC_WITHOUT_HEAD(load_good_and_empty);
ATF_TC_BODY(load_good_and_empty, tc)
{
	struct device_store_device a, b;
	char na[DEVICE_STORE_NAME_SIZE], nb[DEVICE_STORE_NAME_SIZE];
	int dirfd;

	dirfd = fresh_dir();
	ATF_CHECK_EQ(0, load(dirfd, getuid()));
	ATF_CHECK_EQ(0, L.nlog);
	le_device(&a);
	full_device(&b);
	saved(dirfd, &a, na);
	saved(dirfd, &b, nb);
	ATF_CHECK_EQ(2, load(dirfd, getuid()));
	ATF_CHECK(found(a.id) && found(b.id));
	ATF_CHECK_EQ(0, L.nlog);
	close(dirfd);
}

/* Row 1: a temporary file is deleted, it was never finished */
ATF_TC_WITHOUT_HEAD(load_temporary);
ATF_TC_BODY(load_temporary, tc)
{
	struct device_store_device a;
	char na[DEVICE_STORE_NAME_SIZE], tmp[DEVICE_STORE_NAME_SIZE];
	int dirfd;

	dirfd = fresh_dir();
	le_device(&a);
	saved(dirfd, &a, na);
	device_store_file(a.id, ".device.tmp", tmp);
	put_file(dirfd, tmp, "bluetooth-dev", 13, 0600);
	ATF_CHECK_EQ(1, load(dirfd, getuid()));
	ATF_CHECK(!exists(dirfd, tmp));
	ATF_CHECK(logged(tmp));
	ATF_CHECK(same_text(dirfd, na, &a));
	close(dirfd);
}

/*
 * The GATT cache (task F4b): saved and read back as bytes; read only as
 * section 4 says; an empty or too long one deleted; an unfinished one
 * deleted by a load; all of it deleted by forget.
 */
ATF_TC_WITHOUT_HEAD(cache_files);
ATF_TC_BODY(cache_files, tc)
{
	static uint8_t big[DEVICE_STORE_CACHE_MAX + 1], buf[64];
	struct device_store_device a;
	char na[DEVICE_STORE_NAME_SIZE], nc[DEVICE_STORE_NAME_SIZE];
	char tmp[DEVICE_STORE_NAME_SIZE];
	int dirfd;

	dirfd = fresh_dir();
	le_device(&a);
	saved(dirfd, &a, na);
	device_store_file(a.id, ".cache", nc);
	memset(&L, 0, sizeof(L));
	ATF_CHECK_EQ(-1, device_store_cache_load(dirfd, getuid(), a.id, buf,
	    sizeof(buf), on_log, NULL));
	ATF_CHECK_EQ(ENOENT, errno);
	ATF_CHECK_EQ(0, device_store_cache_save(dirfd, a.id,
	    (const uint8_t *)"\0\1cache", 7));
	ATF_CHECK_EQ(7, device_store_cache_load(dirfd, getuid(), a.id, buf,
	    sizeof(buf), on_log, NULL));
	ATF_CHECK(memcmp(buf, "\0\1cache", 7) == 0);
	/* Longer than the buffer given: damaged, deleted */
	ATF_CHECK_EQ(-1, device_store_cache_load(dirfd, getuid(), a.id, buf,
	    4, on_log, NULL));
	ATF_CHECK_EQ(EFBIG, errno);
	ATF_CHECK(!exists(dirfd, nc));
	ATF_CHECK(logged(nc));
	/* Empty: the same */
	put_file(dirfd, nc, "", 0, 0600);
	ATF_CHECK_EQ(-1, device_store_cache_load(dirfd, getuid(), a.id, buf,
	    sizeof(buf), on_log, NULL));
	ATF_CHECK(!exists(dirfd, nc));
	/* Open to others: not used, left alone */
	put_file(dirfd, nc, "abc", 3, 0644);
	ATF_CHECK_EQ(-1, device_store_cache_load(dirfd, getuid(), a.id, buf,
	    sizeof(buf), on_log, NULL));
	ATF_CHECK_EQ(EPERM, errno);
	ATF_CHECK(exists(dirfd, nc));
	/* Delete: also when there is none */
	ATF_CHECK_EQ(0, device_store_cache_delete(dirfd, a.id));
	ATF_CHECK(!exists(dirfd, nc));
	ATF_CHECK_EQ(0, device_store_cache_delete(dirfd, a.id));
	/* What cannot be saved */
	ATF_CHECK_EQ(-1, device_store_cache_save(dirfd, a.id, big, 0));
	ATF_CHECK_EQ(-1, device_store_cache_save(dirfd, a.id, big,
	    sizeof(big)));
	ATF_CHECK_EQ(EINVAL, errno);
	ATF_CHECK_EQ(0, device_store_cache_save(dirfd, a.id, big,
	    sizeof(big) - 1));
	/* Unfinished: deleted by a load, which the cache does not disturb */
	device_store_file(a.id, ".cache.tmp", tmp);
	put_file(dirfd, tmp, "x", 1, 0600);
	ATF_CHECK_EQ(1, load(dirfd, getuid()));
	ATF_CHECK(!exists(dirfd, tmp));
	ATF_CHECK(logged(tmp));
	ATF_CHECK(exists(dirfd, nc));
	/* Forget: the cache and an unfinished one too */
	put_file(dirfd, tmp, "x", 1, 0600);
	ATF_CHECK_EQ(0, device_store_forget(dirfd, a.id));
	ATF_CHECK(!exists(dirfd, nc) && !exists(dirfd, tmp) &&
	    !exists(dirfd, na));
	close(dirfd);
}

/*
 * The SDP record (task G7b, D456): saved, read, deleted and forgotten as
 * the cache is, beside it and apart from it, with its own limit.
 */
ATF_TC_WITHOUT_HEAD(sdp_files);
ATF_TC_BODY(sdp_files, tc)
{
	static uint8_t big[DEVICE_STORE_SDP_MAX + 1], buf[64];
	struct device_store_device a;
	char na[DEVICE_STORE_NAME_SIZE], ns[DEVICE_STORE_NAME_SIZE];
	char nc[DEVICE_STORE_NAME_SIZE], tmp[DEVICE_STORE_NAME_SIZE];
	int dirfd;

	dirfd = fresh_dir();
	le_device(&a);
	saved(dirfd, &a, na);
	device_store_file(a.id, ".sdp", ns);
	device_store_file(a.id, ".cache", nc);
	ATF_CHECK_STREQ(ns + 2 * DEVICE_STORE_ID_SIZE, ".sdp");
	memset(&L, 0, sizeof(L));
	ATF_CHECK_EQ(-1, device_store_sdp_load(dirfd, getuid(), a.id, buf,
	    sizeof(buf), on_log, NULL));
	ATF_CHECK_EQ(ENOENT, errno);
	ATF_CHECK_EQ(0, device_store_sdp_save(dirfd, a.id,
	    (const uint8_t *)"BTSD\1sdp", 8));
	ATF_CHECK_EQ(0, device_store_cache_save(dirfd, a.id,
	    (const uint8_t *)"cache", 5));
	ATF_CHECK_EQ(8, device_store_sdp_load(dirfd, getuid(), a.id, buf,
	    sizeof(buf), on_log, NULL));
	ATF_CHECK(memcmp(buf, "BTSD\1sdp", 8) == 0);
	ATF_CHECK_EQ(5, device_store_cache_load(dirfd, getuid(), a.id, buf,
	    sizeof(buf), on_log, NULL));
	/* Longer than the buffer: damaged, deleted, the cache left */
	ATF_CHECK_EQ(-1, device_store_sdp_load(dirfd, getuid(), a.id, buf,
	    4, on_log, NULL));
	ATF_CHECK_EQ(EFBIG, errno);
	ATF_CHECK(!exists(dirfd, ns));
	ATF_CHECK(logged(ns));
	ATF_CHECK(exists(dirfd, nc));
	/* Open to others: not used, left alone */
	put_file(dirfd, ns, "abc", 3, 0644);
	ATF_CHECK_EQ(-1, device_store_sdp_load(dirfd, getuid(), a.id, buf,
	    sizeof(buf), on_log, NULL));
	ATF_CHECK_EQ(EPERM, errno);
	ATF_CHECK(exists(dirfd, ns));
	/* Delete: this one only, and also when there is none */
	ATF_CHECK_EQ(0, device_store_sdp_delete(dirfd, a.id));
	ATF_CHECK(!exists(dirfd, ns) && exists(dirfd, nc));
	ATF_CHECK_EQ(0, device_store_sdp_delete(dirfd, a.id));
	/* What cannot be saved */
	ATF_CHECK_EQ(-1, device_store_sdp_save(dirfd, a.id, big, 0));
	ATF_CHECK_EQ(-1, device_store_sdp_save(dirfd, a.id, big,
	    sizeof(big)));
	ATF_CHECK_EQ(EINVAL, errno);
	ATF_CHECK_EQ(0, device_store_sdp_save(dirfd, a.id, big,
	    sizeof(big) - 1));
	/* Unfinished: deleted by a load, which the record does not disturb */
	device_store_file(a.id, ".sdp.tmp", tmp);
	put_file(dirfd, tmp, "x", 1, 0600);
	ATF_CHECK_EQ(1, load(dirfd, getuid()));
	ATF_CHECK(!exists(dirfd, tmp));
	ATF_CHECK(logged(tmp));
	ATF_CHECK(exists(dirfd, ns));
	/* Forget: the record, an unfinished one, the cache, the device */
	put_file(dirfd, tmp, "x", 1, 0600);
	ATF_CHECK_EQ(0, device_store_forget(dirfd, a.id));
	ATF_CHECK(!exists(dirfd, ns) && !exists(dirfd, tmp) &&
	    !exists(dirfd, nc) && !exists(dirfd, na));
	close(dirfd);
}

/* Row 2: a damaged file is renamed to .damaged, the rest goes on */
ATF_TC_WITHOUT_HEAD(load_damaged);
ATF_TC_BODY(load_damaged, tc)
{
	struct device_store_device a, b;
	char na[DEVICE_STORE_NAME_SIZE], nb[DEVICE_STORE_NAME_SIZE];
	char dmg[DEVICE_STORE_NAME_SIZE + 8], big[DEVICE_STORE_FILE_MAX + 1];
	char buf[64];
	int dirfd;

	dirfd = fresh_dir();
	le_device(&a);
	full_device(&b);
	saved(dirfd, &a, na);
	saved(dirfd, &b, nb);
	put_file(dirfd, nb, "bluetooth-device 0\naddress", 26, 0600);
	ATF_CHECK_EQ(1, load(dirfd, getuid()));
	ATF_CHECK(found(a.id) && !found(b.id));
	ATF_CHECK(logged(nb));
	snprintf(dmg, sizeof(dmg), "%s.damaged", nb);
	ATF_CHECK(!exists(dirfd, nb));
	ATF_CHECK_EQ(26, read_file(dirfd, dmg, buf, sizeof(buf)));

	/* Again, over the older .damaged; and a file over the limit */
	put_file(dirfd, nb, "x", 1, 0600);
	memset(big, 'x', sizeof(big));
	put_file(dirfd, na, big, sizeof(big), 0600);
	ATF_CHECK_EQ(0, load(dirfd, getuid()));
	ATF_CHECK_EQ(1, read_file(dirfd, dmg, buf, sizeof(buf)));
	snprintf(dmg, sizeof(dmg), "%s.damaged", na);
	ATF_CHECK(exists(dirfd, dmg));
	ATF_CHECK(!exists(dirfd, na));
	/* .damaged files are left alone afterwards */
	ATF_CHECK_EQ(0, load(dirfd, getuid()));
	ATF_CHECK_EQ(0, L.nlog);
	close(dirfd);
}

/* Row 3: a newer format version is left alone and not used */
ATF_TC_WITHOUT_HEAD(load_newer);
ATF_TC_BODY(load_newer, tc)
{
	static const char f[] = "bluetooth-device 1\nanything\n";
	struct device_store_device a;
	char na[DEVICE_STORE_NAME_SIZE], buf[64];
	int dirfd;

	dirfd = fresh_dir();
	le_device(&a);
	saved(dirfd, &a, na);
	put_file(dirfd, na, f, strlen(f), 0600);
	ATF_CHECK_EQ(0, load(dirfd, getuid()));
	ATF_CHECK(logged(na));
	ATF_CHECK_EQ((int)strlen(f), read_file(dirfd, na, buf, sizeof(buf)));
	ATF_CHECK(memcmp(buf, f, strlen(f)) == 0);
	close(dirfd);
}

/*
 * Row 5: the wrong owner, or open to others, is not used; nor is
 * anything that is not a regular file.  The owner is checked against the
 * uid given, so another uid stands for a file of another owner.
 */
ATF_TC_WITHOUT_HEAD(load_owner_and_mode);
ATF_TC_BODY(load_owner_and_mode, tc)
{
	struct device_store_device a, b;
	char na[DEVICE_STORE_NAME_SIZE], nb[DEVICE_STORE_NAME_SIZE];
	char other[DEVICE_STORE_NAME_SIZE];
	uint8_t id[DEVICE_STORE_ID_SIZE];
	mode_t modes[] = { 0640, 0604, 0660, 0700 };
	size_t i;
	int dirfd;

	dirfd = fresh_dir();
	le_device(&a);
	saved(dirfd, &a, na);
	ATF_CHECK_EQ(0, load(dirfd, getuid() + 1));
	ATF_CHECK(logged(na));
	ATF_CHECK(same_text(dirfd, na, &a));		/* not renamed */

	for (i = 0; i < nitems(modes); i++) {
		ATF_REQUIRE_EQ(0, fchmodat(dirfd, na, modes[i], 0));
		ATF_CHECK_EQ_MSG(modes[i] == 0700 ? 1 : 0,
		    load(dirfd, getuid()), "mode %o", modes[i]);
	}
	ATF_REQUIRE_EQ(0, fchmodat(dirfd, na, 0600, 0));

	/*
	 * A link, a FIFO and a directory under device names.  The link
	 * leads to a good file of another address, so that following it
	 * would add a device.
	 */
	full_device(&b);
	saved(dirfd, &b, nb);
	ATF_REQUIRE_EQ(0, renameat(dirfd, nb, dirfd, "target"));
	ATF_REQUIRE_EQ(0, symlinkat("target", dirfd, nb));
	device_store_new_id(id);
	device_store_file(id, ".device", other);
	ATF_REQUIRE_EQ(0, mkfifoat(dirfd, other, 0600));
	ATF_CHECK_EQ(1, load(dirfd, getuid()));	/* only a */
	ATF_CHECK(logged(nb) && logged(other));
	ATF_REQUIRE_EQ(0, unlinkat(dirfd, other, 0));
	ATF_REQUIRE_EQ(0, mkdirat(dirfd, other, 0700));
	ATF_CHECK_EQ(1, load(dirfd, getuid()));
	ATF_CHECK(logged(other));
	ATF_CHECK(exists(dirfd, nb) && exists(dirfd, other));
	close(dirfd);
}

/* Row 6: two files with one address: both stay, the newer is used */
ATF_TC_WITHOUT_HEAD(load_same_address);
ATF_TC_BODY(load_same_address, tc)
{
	struct device_store_device a, b, c;
	char na[DEVICE_STORE_NAME_SIZE], nb[DEVICE_STORE_NAME_SIZE];
	char nc[DEVICE_STORE_NAME_SIZE];
	struct timespec t[2];
	const uint8_t *first;
	int dirfd;

	dirfd = fresh_dir();
	le_device(&a);
	b = a;
	memcpy(b.alias, "Other", 5);
	b.alias_len = 5;
	saved(dirfd, &a, na);
	saved(dirfd, &b, nb);
	bare_device(&c);				/* another address */
	saved(dirfd, &c, nc);

	t[0].tv_sec = t[1].tv_sec = 1000000;
	t[0].tv_nsec = t[1].tv_nsec = 0;
	ATF_REQUIRE_EQ(0, utimensat(dirfd, na, t, 0));
	t[1].tv_nsec = 1;
	ATF_REQUIRE_EQ(0, utimensat(dirfd, nb, t, 0));
	ATF_CHECK_EQ(2, load(dirfd, getuid()));
	ATF_CHECK(found(b.id) && !found(a.id) && found(c.id));
	ATF_CHECK(logged(na) && !logged(nb));

	t[1].tv_sec = 2000000;
	ATF_REQUIRE_EQ(0, utimensat(dirfd, na, t, 0));
	ATF_CHECK_EQ(2, load(dirfd, getuid()));
	ATF_CHECK(found(a.id) && !found(b.id));

	/* The same time: the first name */
	ATF_REQUIRE_EQ(0, utimensat(dirfd, nb, t, 0));
	first = strcmp(na, nb) < 0 ? a.id : b.id;
	ATF_CHECK_EQ(2, load(dirfd, getuid()));
	ATF_CHECK(found(first));
	ATF_CHECK(exists(dirfd, na) && exists(dirfd, nb));

	/* A public address equal to a static one's octets is another */
	c = a;
	c.addr_type = DEVICE_STORE_ADDR_PUBLIC;
	saved(dirfd, &c, nc);
	ATF_CHECK_EQ(3, load(dirfd, getuid()));
	close(dirfd);
}

/* The limit of 256 devices; other names left alone */
ATF_TC_WITHOUT_HEAD(load_limit_and_others);
ATF_TC_BODY(load_limit_and_others, tc)
{
	struct device_store_device d;
	char name[DEVICE_STORE_NAME_SIZE];
	static const char *const others[] = {
		"adapter", "notes.txt",
		"000F1E2D3C4B5A69788796A5B4C3D2E1.device",	/* upper case */
		"000f1e2d3c4b5a69788796a5b4c3d2e.device",	/* 31 digits */
		"000f1e2d3c4b5a69788796a5b4c3d2e1.devices",
		"000f1e2d3c4b5a69788796a5b4c3d2e1.cache",
		"000f1e2d3c4b5a69788796a5b4c3d2e1.sdp",
		"000f1e2d3c4b5a69788796a5b4c3d2e1.sdp.damaged",
	};
	size_t i;
	int dirfd;

	dirfd = fresh_dir();
	for (i = 0; i < nitems(others); i++)
		put_file(dirfd, others[i], "x", 1, 0600);
	for (i = 0; i < DEVICE_STORE_DEVICES_MAX + 1; i++) {
		bare_device(&d);
		d.addr[0] = (uint8_t)i;
		d.addr[1] = (uint8_t)(i >> 8);
		saved(dirfd, &d, name);
	}
	ATF_CHECK_EQ(DEVICE_STORE_DEVICES_MAX, load(dirfd, getuid()));
	ATF_CHECK_EQ(1, L.nlog);
	for (i = 0; i < nitems(others); i++) {
		ATF_CHECK(exists(dirfd, others[i]));
		ATF_CHECK(!logged(others[i]));
	}
	close(dirfd);
}

/* --- In capability mode (test 6) --- */

/* The rights of device_store.h, checked here one by one. */
#define	NRIGHTS	DEVICE_STORE_NRIGHTS
static const uint64_t store_rights[NRIGHTS] = { DEVICE_STORE_RIGHTS };

/*
 * A directory with a device, an unfinished file, a damaged file and two
 * files of one address.  Returns the IDs of the device and of the newer
 * of the two.
 */
static int
sandbox_dir(uint8_t a_id[DEVICE_STORE_ID_SIZE],
    uint8_t b_id[DEVICE_STORE_ID_SIZE], char *tmp, char *dmg)
{
	struct device_store_device a, b, c, x;
	char name[DEVICE_STORE_NAME_SIZE];
	struct timespec t[2] = { { 1000000, 0 }, { 1000000, 0 } };
	int dirfd;

	dirfd = fresh_dir();
	le_device(&a);
	saved(dirfd, &a, name);
	memcpy(a_id, a.id, DEVICE_STORE_ID_SIZE);
	device_store_file(a.id, ".device.tmp", tmp);
	put_file(dirfd, tmp, "x", 1, 0600);
	bare_device(&x);
	saved(dirfd, &x, name);
	put_file(dirfd, name, "damaged\n", 8, 0600);
	snprintf(dmg, DEVICE_STORE_NAME_SIZE + 8, "%s.damaged", name);
	full_device(&b);
	c = b;
	saved(dirfd, &c, name);
	ATF_REQUIRE_EQ(0, utimensat(dirfd, name, t, 0));
	saved(dirfd, &b, name);
	memcpy(b_id, b.id, DEVICE_STORE_ID_SIZE);
	/* The adapter's: one never finished, one damaged (task E6b) */
	put_file(dirfd, "adapter.tmp", "x", 1, 0600);
	put_file(dirfd, "adapter", "bluetooth-adapter 0\nend", 23, 0600);
	return (dirfd);
}

/*
 * In a child limited to the given rights and in capability mode: read
 * the directory twice, save a new device and replace one, forget one.
 * The exit status is the first step that failed, or 0.
 */
static int
sandboxed(int dirfd, const uint64_t *rights, int nrights,
    const uint8_t a_id[DEVICE_STORE_ID_SIZE],
    const uint8_t b_id[DEVICE_STORE_ID_SIZE])
{
	struct device_store_device n, a;
	cap_rights_t r;
	pid_t pid;
	u_int mode;
	int i, status;

	ATF_REQUIRE((pid = fork()) >= 0);
	if (pid == 0) {
		cap_rights_init(&r);
		for (i = 0; i < nrights; i++)
			cap_rights_set(&r, rights[i]);
		if (cap_rights_limit(dirfd, &r) != 0)
			_exit(100);
		if (cap_enter() != 0 || cap_getmode(&mode) != 0 || mode != 1)
			_exit(101);
		/* The sandbox is real: no path outside the descriptor */
		if (open("/etc/passwd", O_RDONLY) >= 0 || errno != ECAPMODE)
			_exit(102);
		if (load(dirfd, getuid()) != 2 || !found(a_id) ||
		    !found(b_id))
			_exit(1);
		if (load(dirfd, getuid()) != 2)
			_exit(2);
		bare_device(&n);
		n.addr[0] = 0x77;
		device_store_new_id(n.id);
		if (device_store_save(dirfd, &n) != 0)
			_exit(3);
		le_device(&a);
		memcpy(a.id, a_id, DEVICE_STORE_ID_SIZE);
		a.reconnect = 0;
		if (device_store_save(dirfd, &a) != 0)
			_exit(4);
		if (device_store_forget(dirfd, b_id) != 0)
			_exit(5);
		if (load(dirfd, getuid()) != 3)
			_exit(6);
		{
			struct device_store_adapter ad;

			memset(&ad, 0x55, sizeof(ad));
			if (device_store_adapter_load(dirfd, getuid(), &ad,
			    NULL, NULL) != 0 || ad.name_len != 0)
				_exit(7);
			ad.name_len = 4;
			memcpy(ad.name, "Desk", 4);
			if (device_store_adapter_save(dirfd, &ad) != 0)
				_exit(8);
			memset(&ad, 0, sizeof(ad));
			if (device_store_adapter_load(dirfd, getuid(), &ad,
			    NULL, NULL) != 0 || ad.name_len != 4 ||
			    memcmp(ad.name, "Desk", 4) != 0)
				_exit(9);
		}
		_exit(0);
	}
	ATF_REQUIRE_EQ(pid, waitpid(pid, &status, 0));
	ATF_REQUIRE(WIFEXITED(status));
	return (WEXITSTATUS(status));
}

/* Test 6: all of it inside the sandbox */
ATF_TC_WITHOUT_HEAD(sandbox);
ATF_TC_BODY(sandbox, tc)
{
	uint8_t a_id[DEVICE_STORE_ID_SIZE], b_id[DEVICE_STORE_ID_SIZE];
	char tmp[DEVICE_STORE_NAME_SIZE], dmg[DEVICE_STORE_NAME_SIZE + 8];
	char name[DEVICE_STORE_NAME_SIZE];
	struct device_store_device a;
	int dirfd;

	dirfd = sandbox_dir(a_id, b_id, tmp, dmg);
	ATF_REQUIRE_EQ(0, sandboxed(dirfd, store_rights, NRIGHTS, a_id,
	    b_id));
	/* What the sandboxed child did, seen from outside */
	ATF_CHECK(!exists(dirfd, tmp));
	ATF_CHECK(exists(dirfd, dmg));
	device_store_file(b_id, ".device", name);
	ATF_CHECK(!exists(dirfd, name));
	le_device(&a);
	memcpy(a.id, a_id, DEVICE_STORE_ID_SIZE);
	a.reconnect = 0;
	device_store_file(a_id, ".device", name);
	ATF_CHECK(same_text(dirfd, name, &a));
	ATF_CHECK(!exists(dirfd, "adapter.tmp"));
	ATF_CHECK(exists(dirfd, "adapter.damaged"));
	{
		char got[64];
		int n;

		n = read_file(dirfd, "adapter", got, sizeof(got));
		ATF_CHECK(n == 34 && memcmp(got,
		    "bluetooth-adapter 0\nname Desk\nend\n", 34) == 0);
	}
	close(dirfd);
}

/*
 * Each of the rights is needed: without any one, a step fails.  A right
 * that the others include cannot be left out on its own: CAP_LOOKUP,
 * which CAP_RENAMEAT_SOURCE, CAP_RENAMEAT_TARGET and CAP_UNLINKAT
 * contain (sys/sys/capsicum.h in S1a).
 */
ATF_TC_WITHOUT_HEAD(sandbox_rights_needed);
ATF_TC_BODY(sandbox_rights_needed, tc)
{
	uint8_t a_id[DEVICE_STORE_ID_SIZE], b_id[DEVICE_STORE_ID_SIZE];
	char tmp[DEVICE_STORE_NAME_SIZE], dmg[DEVICE_STORE_NAME_SIZE + 8];
	uint64_t fewer[NRIGHTS];
	cap_rights_t r;
	int dirfd, i, j, n, step;

	for (i = 0; i < NRIGHTS; i++) {
		cap_rights_init(&r);
		for (j = n = 0; j < NRIGHTS; j++)
			if (j != i) {
				fewer[n++] = store_rights[j];
				cap_rights_set(&r, store_rights[j]);
			}
		if (cap_rights_is_set(&r, store_rights[i])) {
			ATF_CHECK_MSG(store_rights[i] == CAP_LOOKUP,
			    "right %d is included in the others", i);
			continue;
		}
		dirfd = sandbox_dir(a_id, b_id, tmp, dmg);
		step = sandboxed(dirfd, fewer, n, a_id, b_id);
		ATF_CHECK_MSG(step != 0 && step < 100,
		    "without right %d: step %d", i, step);
		close(dirfd);
	}
}

/* Task E6b: the adapter's file, its text (D123, store.md section 2). */
ATF_TC_WITHOUT_HEAD(adapter_text);
ATF_TC_BODY(adapter_text, tc)
{
	static const char *const bad[] = {
		"",
		"bluetooth-adapter 0\n",			/* no end */
		"bluetooth-adapter 0\nend",			/* cut */
		"bluetooth-device 0\nend\n",
		"bluetooth-adapter 00\nend\n",
		"bluetooth-adapter 0\nname\nend\n",		/* empty */
		"bluetooth-adapter 0\nname a\nname b\nend\n",
		"bluetooth-adapter 0\non no\nend\n",	/* not saved */
		"bluetooth-adapter 0\ndefault yes\nend\n",
		"bluetooth-adapter 0\nname %41\nend\n",	/* A is plain */
		"bluetooth-adapter 0\nname a b\nend\n",
		"bluetooth-adapter 0\nend\nname a\n",
		"bluetooth-adapter 0\n name a\nend\n",
	};
	struct device_store_adapter a, b;
	char buf[DEVICE_STORE_FILE_MAX];
	const char *why;
	size_t i;
	int len;

	memset(&a, 0, sizeof(a));
	len = device_store_adapter_format(&a, buf, sizeof(buf));
	ATF_REQUIRE_EQ(24, len);
	ATF_CHECK(memcmp(buf, "bluetooth-adapter 0\nend\n", 24) == 0);
	memcpy(a.name, "Desk 1\xe2\x80\x99s", 10);
	a.name_len = 10;
	len = device_store_adapter_format(&a, buf, sizeof(buf));
	ATF_REQUIRE(len > 0);
	buf[len] = '\0';
	ATF_CHECK_STREQ("bluetooth-adapter 0\nname Desk%201%e2%80%99s\nend\n",
	    buf);
	memset(&b, 0x55, sizeof(b));
	ATF_REQUIRE_EQ(0, device_store_adapter_parse(buf, len, &b, NULL));
	ATF_CHECK_EQ(10, (int)b.name_len);
	ATF_CHECK(memcmp(b.name, a.name, 10) == 0);
	/* Every octet value, at the longest. */
	for (i = 0; i < DEVICE_STORE_NAME_MAX; i++)
		a.name[i] = (uint8_t)i;
	a.name_len = DEVICE_STORE_NAME_MAX;
	len = device_store_adapter_format(&a, buf, sizeof(buf));
	ATF_REQUIRE(len > 0);
	ATF_REQUIRE_EQ(0, device_store_adapter_parse(buf, len, &b, NULL));
	ATF_CHECK(b.name_len == a.name_len &&
	    memcmp(b.name, a.name, a.name_len) == 0);
	a.name_len = DEVICE_STORE_NAME_MAX + 1;
	errno = 0;
	ATF_CHECK_EQ(-1, device_store_adapter_format(&a, buf, sizeof(buf)));
	ATF_CHECK_EQ(EINVAL, errno);
	a.name_len = 4;
	ATF_CHECK_EQ(-1, device_store_adapter_format(&a, buf, 10));
	ATF_CHECK_EQ(ENOSPC, errno);
	for (i = 0; i < nitems(bad); i++) {
		memset(&b, 0x55, sizeof(b));
		why = NULL;
		ATF_CHECK_EQ_MSG(DEVICE_STORE_DAMAGED,
		    device_store_adapter_parse(bad[i], strlen(bad[i]), &b,
		    &why), "bad[%zu]", i);
		ATF_CHECK_MSG(why != NULL, "bad[%zu] has no reason", i);
		ATF_CHECK_EQ_MSG(0x55, b.name[0], "bad[%zu] changed it", i);
	}
	ATF_CHECK_EQ(DEVICE_STORE_NEWER, device_store_adapter_parse(
	    "bluetooth-adapter 2\nwhatever\n", 29, &b, NULL));
}

/* G2b2b: `ssp off`, and with it version 1; version 0 without it. */
ATF_TC_WITHOUT_HEAD(adapter_ssp);
ATF_TC_BODY(adapter_ssp, tc)
{
	static const char *const bad[] = {
		"bluetooth-adapter 0\nssp off\nend\n",	/* not in 0 */
		"bluetooth-adapter 1\nssp on\nend\n",
		"bluetooth-adapter 1\nssp off\nssp off\nend\n",
		"bluetooth-adapter 1\nssp\nend\n",
		"bluetooth-adapter 1\nwhatever\nend\n",
	};
	struct device_store_adapter a, b;
	char buf[DEVICE_STORE_FILE_MAX];
	size_t i;
	int len;

	memset(&a, 0, sizeof(a));
	a.ssp_off = 1;
	len = device_store_adapter_format(&a, buf, sizeof(buf));
	ATF_REQUIRE(len > 0);
	buf[len] = '\0';
	ATF_CHECK_STREQ("bluetooth-adapter 1\nssp off\nend\n", buf);
	memset(&b, 0, sizeof(b));
	ATF_REQUIRE_EQ(0, device_store_adapter_parse(buf, len, &b, NULL));
	ATF_CHECK(b.ssp_off);
	memcpy(a.name, "Desk", 4);
	a.name_len = 4;
	len = device_store_adapter_format(&a, buf, sizeof(buf));
	ATF_REQUIRE(len > 0);
	buf[len] = '\0';
	ATF_CHECK_STREQ("bluetooth-adapter 1\nname Desk\nssp off\nend\n",
	    buf);
	memset(&b, 0, sizeof(b));
	ATF_REQUIRE_EQ(0, device_store_adapter_parse(buf, len, &b, NULL));
	ATF_CHECK(b.ssp_off && b.name_len == 4);
	/* A version 1 file without it is read too: on. */
	ATF_REQUIRE_EQ(0, device_store_adapter_parse(
	    "bluetooth-adapter 1\nend\n", 24, &b, NULL));
	ATF_CHECK(!b.ssp_off);
	for (i = 0; i < nitems(bad); i++)
		ATF_CHECK_EQ_MSG(DEVICE_STORE_DAMAGED,
		    device_store_adapter_parse(bad[i], strlen(bad[i]), &b,
		    NULL), "bad[%zu]", i);
}

/* Task E6b: the adapter's file saved and read, as section 4 says. */
ATF_TC_WITHOUT_HEAD(adapter_files);
ATF_TC_BODY(adapter_files, tc)
{
	struct device_store_adapter a, b;
	char got[64];
	int dirfd;

	dirfd = fresh_dir();
	/* None: nothing set. */
	memset(&L, 0, sizeof(L));
	memset(&b, 0x55, sizeof(b));
	ATF_CHECK_EQ(0, device_store_adapter_load(dirfd, getuid(), &b, on_log,
	    NULL));
	ATF_CHECK_EQ(0, (int)b.name_len);
	ATF_CHECK_EQ(0, L.nlog);
	/* Saved, 0600, and read back; replaced in one step. */
	memset(&a, 0, sizeof(a));
	memcpy(a.name, "Desk", 4);
	a.name_len = 4;
	ATF_REQUIRE_EQ(0, device_store_adapter_save(dirfd, &a));
	{
		struct stat st;

		ATF_REQUIRE_EQ(0, fstatat(dirfd, "adapter", &st, 0));
		ATF_CHECK_EQ(0600, st.st_mode & 0777);
	}
	ATF_CHECK_EQ(0, device_store_adapter_load(dirfd, getuid(), &b, on_log,
	    NULL));
	ATF_CHECK(b.name_len == 4 && memcmp(b.name, "Desk", 4) == 0);
	a.name_len = 0;
	ATF_REQUIRE_EQ(0, device_store_adapter_save(dirfd, &a));
	ATF_CHECK_EQ(24, read_file(dirfd, "adapter", got, sizeof(got)));
	ATF_CHECK(!exists(dirfd, "adapter.tmp"));
	/* One never finished: deleted. */
	put_file(dirfd, "adapter.tmp", "bluetooth-adapter 0\n", 20, 0600);
	memset(&L, 0, sizeof(L));
	ATF_CHECK_EQ(0, device_store_adapter_load(dirfd, getuid(), &b, on_log,
	    NULL));
	ATF_CHECK(!exists(dirfd, "adapter.tmp"));
	ATF_CHECK(logged("adapter.tmp"));
	/* Open to others, or not ours: not used, left where it is. */
	put_file(dirfd, "adapter", "bluetooth-adapter 0\nname X\nend\n", 31,
	    0644);
	memset(&L, 0, sizeof(L));
	ATF_CHECK_EQ(0, device_store_adapter_load(dirfd, getuid(), &b, on_log,
	    NULL));
	ATF_CHECK_EQ(0, (int)b.name_len);
	ATF_CHECK(logged("adapter"));
	ATF_CHECK(exists(dirfd, "adapter"));
	ATF_REQUIRE_EQ(0, fchmodat(dirfd, "adapter", 0600, 0));
	memset(&L, 0, sizeof(L));
	ATF_CHECK_EQ(0, device_store_adapter_load(dirfd, getuid() + 1, &b,
	    on_log, NULL));
	ATF_CHECK_EQ(0, (int)b.name_len);
	ATF_CHECK(logged("adapter"));
	/* A link: not followed. */
	ATF_REQUIRE_EQ(0, renameat(dirfd, "adapter", dirfd, "real"));
	ATF_REQUIRE_EQ(0, symlinkat("real", dirfd, "adapter"));
	memset(&L, 0, sizeof(L));
	ATF_CHECK_EQ(0, device_store_adapter_load(dirfd, getuid(), &b, on_log,
	    NULL));
	ATF_CHECK_EQ(0, (int)b.name_len);
	ATF_CHECK(logged("adapter"));
	ATF_REQUIRE_EQ(0, unlinkat(dirfd, "adapter", 0));
	/* Damaged: put aside, nothing set. */
	put_file(dirfd, "adapter", "bluetooth-adapter 0\nname\nend\n", 29,
	    0600);
	memset(&L, 0, sizeof(L));
	ATF_CHECK_EQ(0, device_store_adapter_load(dirfd, getuid(), &b, on_log,
	    NULL));
	ATF_CHECK_EQ(0, (int)b.name_len);
	ATF_CHECK(logged("adapter"));
	ATF_CHECK(!exists(dirfd, "adapter"));
	ATF_CHECK(exists(dirfd, "adapter.damaged"));
	/* A newer version's: left alone. */
	put_file(dirfd, "adapter", "bluetooth-adapter 2\nname X\nend\n", 31,
	    0600);
	memset(&L, 0, sizeof(L));
	ATF_CHECK_EQ(DEVICE_STORE_NEWER, device_store_adapter_load(dirfd,
	    getuid(), &b, on_log, NULL));
	ATF_CHECK_EQ(0, (int)b.name_len);
	ATF_CHECK(logged("adapter"));
	ATF_CHECK_EQ(31, read_file(dirfd, "adapter", got, sizeof(got)));
	/* Device files are not taken for it, nor it for one. */
	ATF_CHECK_EQ(0, load(dirfd, getuid()));
	close(dirfd);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, adapter_ssp);

	ATF_TP_ADD_TC(tp, round_trip_all_lines);
	ATF_TP_ADD_TC(tp, exact_text);
	ATF_TP_ADD_TC(tp, cut_off_everywhere);
	ATF_TP_ADD_TC(tp, random_and_changed);
	ATF_TP_ADD_TC(tp, refused_files);
	ATF_TP_ADD_TC(tp, newer_version);
	ATF_TP_ADD_TC(tp, format_refuses);
	ATF_TP_ADD_TC(tp, ids_and_names);
	ATF_TP_ADD_TC(tp, save_and_replace);
	ATF_TP_ADD_TC(tp, save_refuses_invalid);
	ATF_TP_ADD_TC(tp, stop_at_each_step);
	ATF_TP_ADD_TC(tp, disk_full);
	ATF_TP_ADD_TC(tp, save_fails_cleanly);
	ATF_TP_ADD_TC(tp, forget);
	ATF_TP_ADD_TC(tp, load_good_and_empty);
	ATF_TP_ADD_TC(tp, load_temporary);
	ATF_TP_ADD_TC(tp, cache_files);
	ATF_TP_ADD_TC(tp, sdp_files);
	ATF_TP_ADD_TC(tp, load_damaged);
	ATF_TP_ADD_TC(tp, load_newer);
	ATF_TP_ADD_TC(tp, load_owner_and_mode);
	ATF_TP_ADD_TC(tp, load_same_address);
	ATF_TP_ADD_TC(tp, load_limit_and_others);
	ATF_TP_ADD_TC(tp, sandbox);
	ATF_TP_ADD_TC(tp, adapter_text);
	ATF_TP_ADD_TC(tp, adapter_files);
	ATF_TP_ADD_TC(tp, sandbox_rights_needed);

	return (atf_no_error());
}
