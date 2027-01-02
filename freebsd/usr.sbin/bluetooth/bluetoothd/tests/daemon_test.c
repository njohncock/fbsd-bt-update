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
 * Tests of daemon.c and hid.c (task C6): the fake engine of fake_le.c
 * gives events in any order, socket pairs stand in for /dev/bthid with
 * its ioctls recorded, and the store is the test's own directory.
 */

#include <sys/param.h>
#include <sys/ioctl.h>
#include <sys/nv.h>
#include <sys/socket.h>
#include <sys/stat.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <dev/hid/bthid.h>

#include "clock.h"
#include "daemon.h"
#include "device_store.h"
#include "fake_le.h"
#include "hid.h"
#include "sdp.h"
#include "le.h"

#define	DIR_NAME	"001122aabbcc"	/* fake_le.c's adapter */
#define	EVENTS_MAX	512

static struct daemon	*D;
static struct daemon_event E[EVENTS_MAX];
static int		 nE, iE;
static bool		 discard;
static time_t		 now_;
static int		 storefd = -1, dirfd_ = -1;
/* A reply whose file is looked for when it is told. */
static uint32_t		 check_req;
static char		 check_file[64];
static int		 check_found = -1;

/* The fake /dev/bthid. */
struct fb {
	bool		open;
	bool		created;
	int		fd, peer;
	char		name[BTHID_MAX_NAME + 1];
	char		id[BTHID_MAX_NAME + 1];
	uint8_t		desc[BTHID_MAX_DESCRIPTOR];
	size_t		desc_len;
	bool		has_vendor;
	uint64_t	vendor, product, version;
	int		nlink;
	uint32_t	link[16];
	int		queued_at_down;	/* reports waiting when set down */
	int		nanswer;
	struct bthid_answer ans[16];
	uint8_t		ans_data[16][64];	/* the first octets */
};
static struct fb	FB[64];
static int		nFB, ncreate;
static uint32_t		info_version;
static int		create_error;

static time_t
fclock(void)
{
	return (now_);
}

static int64_t		now_ms_;

static uint64_t
fms(void)
{
	return ((uint64_t)now_ms_);
}

static void
collect(void *arg, const struct daemon_event *ev)
{
	(void)arg;
	if (ev->kind == DAEMON_REPLY && check_req != 0 &&
	    ev->req == check_req)
		check_found = faccessat(dirfd_, check_file, F_OK, 0) == 0;
	if (discard || nE == EVENTS_MAX) {
		ATF_REQUIRE(discard);
		return;
	}
	E[nE++] = *ev;
}

static int
fb_open(int *fd)
{
	int sv[2];

	ATF_REQUIRE(nFB < (int)nitems(FB));
	ATF_REQUIRE_EQ(0, socketpair(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK, 0,
	    sv));
	memset(&FB[nFB], 0, sizeof(FB[nFB]));
	FB[nFB].open = true;
	FB[nFB].fd = sv[0];
	FB[nFB].peer = sv[1];
	nFB++;
	*fd = sv[0];
	return (0);
}

static struct fb *
fb_by_fd(int fd)
{
	int i;

	for (i = nFB - 1; i >= 0; i--)
		if (FB[i].fd == fd)
			return (&FB[i]);
	return (NULL);
}

static int
fb_ioctl(int fd, unsigned long cmd, void *arg)
{
	struct fb *f;
	nvlist_t *nvl;
	const void *p;
	size_t len;

	ATF_REQUIRE((f = fb_by_fd(fd)) != NULL);
	switch (cmd) {
	case BTHID_GET_INFO: {
		struct bthid_info *i = arg;

		memset(i, 0, sizeof(*i));
		i->version = info_version;
		i->max_descriptor = BTHID_MAX_DESCRIPTOR;
		i->max_report = BTHID_MAX_REPORT;
		return (0);
	}
	case BTHID_CREATE: {
		struct bthid_create *c = arg;

		ATF_CHECK_EQ(c->version, BTHID_VERSION);
		ATF_REQUIRE((nvl = nvlist_unpack((void *)(uintptr_t)c->data,
		    c->length, 0)) != NULL);
		(void)strlcpy(f->name, nvlist_get_string(nvl,
		    BTHID_KEY_NAME), sizeof(f->name));
		(void)strlcpy(f->id, nvlist_get_string(nvl,
		    BTHID_KEY_DEVICE_ID), sizeof(f->id));
		p = nvlist_get_binary(nvl, BTHID_KEY_DESCRIPTOR, &len);
		ATF_REQUIRE(len <= sizeof(f->desc));
		memcpy(f->desc, p, len);
		f->desc_len = len;
		f->has_vendor = nvlist_exists_number(nvl, BTHID_KEY_VENDOR);
		if (f->has_vendor) {
			f->vendor = nvlist_get_number(nvl, BTHID_KEY_VENDOR);
			f->product = nvlist_get_number(nvl,
			    BTHID_KEY_PRODUCT);
			f->version = nvlist_get_number(nvl,
			    BTHID_KEY_VERSION);
		}
		nvlist_destroy(nvl);
		if (create_error != 0) {
			errno = create_error;
			return (-1);
		}
		f->created = true;
		ncreate++;
		return (0);
	}
	case BTHID_SET_LINK: {
		int q;

		ATF_REQUIRE(f->nlink < 16);
		f->link[f->nlink++] = *(uint32_t *)arg;
		if (*(uint32_t *)arg == 0) {
			ATF_REQUIRE(ioctl(f->peer, FIONREAD, &q) == 0);
			f->queued_at_down = q;
		}
		return (0);
	}
	case BTHID_ANSWER: {
		struct bthid_answer *a = arg;

		ATF_REQUIRE(f->nanswer < 16);
		if (a->length > 0)
			memcpy(f->ans_data[f->nanswer],
			    (void *)(uintptr_t)a->data, MIN(a->length, 64));
		f->ans[f->nanswer++] = *a;
		return (0);
	}
	}
	errno = ENOTTY;
	return (-1);
}

/* A record from the kernel, sent to the daemon. */
static void
fb_record(struct fb *f, uint8_t op, uint32_t seq, uint32_t value,
    const void *data, size_t len)
{
	uint8_t buf[BTHID_MAX_RECORD];
	struct bthid_record r;

	memset(&r, 0, sizeof(r));
	r.operation = op;
	r.sequence = seq;
	r.value = value;
	r.length = (uint32_t)len;
	memcpy(buf, &r, sizeof(r));
	if (len > 0)
		memcpy(buf + sizeof(r), data, len);
	ATF_REQUIRE_EQ((ssize_t)(sizeof(r) + len),
	    send(f->peer, buf, sizeof(r) + len, 0));
}

/* A SET or GET record from the kernel, with its report type and ID. */
static void
fb_ask(struct fb *f, uint8_t op, uint32_t seq, uint8_t type, uint8_t id,
    const void *data, size_t len)
{
	uint8_t buf[BTHID_MAX_RECORD];
	struct bthid_record r;

	memset(&r, 0, sizeof(r));
	r.operation = op;
	r.report_type = type;
	r.report_id = id;
	r.sequence = seq;
	r.length = (uint32_t)len;
	memcpy(buf, &r, sizeof(r));
	if (len > 0)
		memcpy(buf + sizeof(r), data, len);
	ATF_REQUIRE_EQ((ssize_t)(sizeof(r) + len),
	    send(f->peer, buf, sizeof(r) + len, 0));
}

/* An input report written by the daemon, or -1. */
static ssize_t
fb_report(struct fb *f, uint8_t *buf, size_t size)
{
	return (recv(f->peer, buf, size, MSG_DONTWAIT));
}

static void
run(void)
{
	int i;

	for (i = 0; i < 8; i++)
		daemon_run(D);
}

static struct engine_event *
mk(enum engine_event_kind kind, uint32_t dev)
{
	static struct engine_event e;

	memset(&e, 0, sizeof(e));
	e.kind = kind;
	e.dev = dev;
	return (&e);
}

static void
ev_done(uint32_t req, int error)
{
	struct engine_event *e = mk(ENGINE_DONE, 0);

	e->req = req;
	e->error = error;
	fake_event(e);
}

static void
ev(enum engine_event_kind kind, uint32_t dev)
{
	fake_event(mk(kind, dev));
}

static const uint8_t MAP[] = { 0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x85,
    0x01, 0x09, 0x30, 0xc0 };
static const uint8_t MAP2[] = { 0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0xc0 };
/* As long as MAP, one byte different. */
static const uint8_t MAP3[] = { 0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x85,
    0x02, 0x09, 0x30, 0xc0 };

static void
ev_service(uint32_t dev, int index, const uint8_t *map, size_t len,
    uint8_t source)
{
	struct engine_event *e = mk(ENGINE_HID_SERVICE, dev);

	e->hid.index = index;
	e->hid.has_pnp = source != 0;
	e->hid.vendor_source = source;
	e->hid.vendor = 0x1234;
	e->hid.product = 0x5678;
	e->hid.version = 0x0100;
	e->hid.ninput = 1;
	e->hid.map_len = (uint16_t)len;
	memcpy(e->hid.map, map, len);
	fake_event(e);
}

static void
ev_report(uint32_t dev, int index, const void *data, size_t len)
{
	struct engine_event *e = mk(ENGINE_HID_REPORT, dev);

	e->report.index = index;
	e->report.len = (uint16_t)len;
	memcpy(e->report.data, data, len);
	fake_event(e);
}

/* The next event told to the client, which must be of this kind. */
static const struct daemon_event *
next(enum daemon_event_kind kind)
{
	if (iE >= nE) {
		ATF_CHECK_MSG(false, "no event of kind %d", kind);
		return (NULL);
	}
	ATF_CHECK_EQ_MSG(kind, E[iE].kind, "event %d", iE);
	return (E[iE].kind == kind ? &E[iE++] : (iE++, NULL));
}

static void
no_more(void)
{
	ATF_CHECK_EQ_MSG(nE, iE, "%d events not looked at", nE - iE);
	iE = nE;
}

static void
check_reply(uint32_t req, int error)
{
	const struct daemon_event *e;

	if ((e = next(DAEMON_REPLY)) != NULL) {
		ATF_CHECK_EQ(req, e->req);
		ATF_CHECK_EQ_MSG(error, e->error, "req %u: %d, not %d", req,
		    e->error, error);
	}
}

/* A saved device: ID and address from one byte, a key if asked. */
static void
mkrec(struct device_store_device *r, uint8_t b, bool key, bool again,
    const char *name)
{
	memset(r, 0, sizeof(*r));
	memset(r->id, b, sizeof(r->id));
	r->addr[0] = b;
	r->addr[1] = 0x01;
	r->addr[5] = 0xc0;	/* static random: bits 47:46 set */
	r->addr_type = DEVICE_STORE_ADDR_RANDOM_STATIC;
	r->transport = DEVICE_STORE_LE;
	r->reconnect = again;
	r->name_len = strlen(name);
	memcpy(r->name, name, r->name_len);
	if (key) {
		r->ltk.have = 1;
		memset(r->ltk.key, 0x40 + b, sizeof(r->ltk.key));
		r->ltk.size = 16;
		r->ltk.sc = 1;
	}
}

static void
preload(const struct device_store_device *r)
{
	int fd;

	if (mkdir(DIR_NAME, 0700) != 0)
		ATF_REQUIRE_EQ(EEXIST, errno);
	ATF_REQUIRE((fd = open(DIR_NAME, O_RDONLY | O_DIRECTORY)) >= 0);
	ATF_REQUIRE_EQ(0, device_store_save(fd, r));
	close(fd);
}

/* bluetoothd.casper's copy of hcsecd's files (task G12). */
static const char *h_conf, *h_keys;
static int h_error, h_calls;

static int
fake_hcsecd(void **conf, size_t *clen, void **keys, size_t *klen)
{
	h_calls++;
	*conf = *keys = NULL;
	*clen = *klen = 0;
	if (h_error != 0)
		return (h_error);
	if (h_conf != NULL) {
		*clen = strlen(h_conf);
		ATF_REQUIRE((*conf = strdup(h_conf)) != NULL);
	}
	if (h_keys != NULL) {
		*klen = strlen(h_keys);
		ATF_REQUIRE((*keys = strdup(h_keys)) != NULL);
	}
	return (0);
}

/* classic_new() fails with it at the next start (task G2a). */
static int classic_error;
/* The Classic start is ended by the test, not at once (G2b1). */
static bool classic_hold;

static void
start_named(const char *name)
{
	nE = iE = 0;
	discard = false;
	check_req = 0;
	check_found = -1;
	now_ = 100;
	clock_s_fn = fclock;
	hid_open = fb_open;
	hid_ioctl = fb_ioctl;
	memset(FB, 0, sizeof(FB));
	nFB = ncreate = 0;
	info_version = BTHID_VERSION;
	create_error = 0;
	fake_reset();
	fake.classic_new_error = classic_error;	/* G2a */
	fake.classic_hold = classic_hold;	/* G2b1 */
	daemon_hcsecd_read_fn = fake_hcsecd;	/* G12 */
	ATF_REQUIRE((storefd = open(".", O_RDONLY | O_DIRECTORY)) >= 0);
	ATF_REQUIRE((D = daemon_new("ubt0", storefd, name, collect, NULL)) !=
	    NULL);
	ATF_REQUIRE((dirfd_ = openat(storefd, DIR_NAME,
	    O_RDONLY | O_DIRECTORY)) >= 0);
}

static void
start(void)
{
	start_named(NULL);
	ev_done(fake.start_req, 0);
	run();
}

static void
stop(void)
{
	daemon_free(D);
	D = NULL;
	ATF_CHECK(!fake.live);
	close(dirfd_);
	close(storefd);
}

/* The engine number of a device in the reconnect list. */
static uint32_t
num_of(uint8_t b)
{
	size_t i;

	for (i = 0; i < fake.nlist; i++)
		if (fake.list[i].addr[0] == b)
			return (fake.list[i].dev);
	ATF_CHECK_MSG(false, "device %02x not in the reconnect list", b);
	return (0);
}

static void
id_text(uint8_t b, int index, char *out, size_t size)
{
	char *p = out;
	int i;

	for (i = 0; i < DEVICE_STORE_ID_SIZE; i++, p += 2)
		(void)snprintf(p, 3, "%02x", b);
	(void)snprintf(p, size - 32, "-%d", index);
}

static void
file_of(const uint8_t *id, char *out)
{
	device_store_file(id, ".device", out);
}

/* A known device connected and secured, its one service ready. */
static uint32_t
mouse_ready(uint8_t b)
{
	uint32_t n = num_of(b);

	ev(ENGINE_CONNECTED, n);
	ev(ENGINE_SECURED, n);
	ev_service(n, 0, MAP, sizeof(MAP), 2);
	ev(ENGINE_HID_READY, n);
	run();
	iE = nE;	/* its device events are not looked at */
	return (n);
}

/* Starting: the store is read and the reconnect list set once started. */
ATF_TC_WITHOUT_HEAD(starting);
ATF_TC_BODY(starting, tc)
{
	struct device_store_device a, b, c;
	struct daemon_device list[8];
	struct stat st;

	mkrec(&a, 0xa1, true, true, "Mouse");
	mkrec(&b, 0xb2, false, true, "No key");
	mkrec(&c, 0xc3, true, false, "Not again");
	preload(&a);
	preload(&b);
	preload(&c);
	start_named("Test laptop");
	ATF_CHECK_STREQ("Test laptop", fake.name);
	ATF_REQUIRE_EQ(0, fstat(dirfd_, &st));
	ATF_CHECK_EQ(0700, st.st_mode & 0777);
	ATF_CHECK_EQ(3, (int)daemon_devices(D, list, 8));
	/* Not before the engine has started. */
	run();
	ATF_CHECK_EQ(0, fake.nreconnect);
	ev_done(fake.start_req, 0);
	run();
	ATF_REQUIRE_EQ(1, fake.nreconnect);
	ATF_REQUIRE_EQ(1, (int)fake.nlist);
	ATF_CHECK_EQ(0xa1, fake.list[0].addr[0]);
	ATF_CHECK_EQ(ENGINE_ADDR_RANDOM, fake.list[0].addr_type);
	ATF_CHECK(fake.list[0].key.present);
	ATF_CHECK(memcmp(fake.list[0].key.ltk, a.ltk.key, 16) == 0);
	ATF_CHECK(fake.list[0].key.sc);
	ATF_CHECK_EQ(16, fake.list[0].key.size);
	ATF_CHECK(fake.list[0].dev != 0);
	no_more();
	stop();

	/* An engine that could not start sets nothing. */
	start_named(NULL);
	ATF_CHECK_STREQ("", fake.name);
	ev_done(fake.start_req, EIO);
	run();
	ATF_CHECK_EQ(0, fake.nreconnect);
	no_more();
	stop();
}

/* The scanning test's device is found again. */
static void
find_thing(void)
{
	struct engine_event *f = mk(ENGINE_FOUND, 0);

	f->found.addr_type = ENGINE_ADDR_RANDOM;
	f->found.addr[0] = 0x55;
	f->found.addr[5] = 0xc0;
	fake_event(f);
}

static void
scan_off(uint32_t req)
{
	ATF_CHECK_EQ(0, daemon_scan(D, req, false));
	ev_done(fake.scan_req, 0);
	run();
	check_reply(req, 0);
}

/* Found devices: an ID each, once a second, gone a minute after the scan. */
ATF_TC_WITHOUT_HEAD(scanning);
ATF_TC_BODY(scanning, tc)
{
	struct device_store_device a;
	const struct daemon_event *e;
	struct engine_event *f;
	uint8_t id[DAEMON_ID_SIZE], zero[DAEMON_ID_SIZE];

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	start();
	ATF_CHECK_EQ(0, daemon_scan(D, 10, true));
	ATF_CHECK(fake.scan_on);
	ev_done(fake.scan_req, 0);
	run();
	check_reply(10, 0);

	f = mk(ENGINE_FOUND, 0);
	f->found.addr_type = ENGINE_ADDR_RANDOM;
	f->found.addr[0] = 0x55;
	f->found.addr[5] = 0xc0;
	f->found.name_len = 5;
	memcpy(f->found.name, "Thing", 5);
	f->found.has_appearance = true;
	f->found.appearance = 0x03c2;
	f->found.rssi = -40;
	fake_event(f);
	run();
	memset(zero, 0, sizeof(zero));
	if ((e = next(DAEMON_FOUND)) != NULL) {
		ATF_CHECK(memcmp(e->device.id, zero, sizeof(zero)) != 0);
		memcpy(id, e->device.id, sizeof(id));
		ATF_CHECK_EQ(5, (int)e->device.name_len);
		ATF_CHECK(memcmp(e->device.name, "Thing", 5) == 0);
		ATF_CHECK(!e->device.paired);
		ATF_CHECK(e->device.has_appearance);
		ATF_CHECK_EQ(0x03c2, e->device.appearance);
		ATF_CHECK_EQ(-40, e->device.rssi);
	}
	/* Again in the same second: not told; a second later: told. */
	f = mk(ENGINE_FOUND, 0);
	f->found.addr_type = ENGINE_ADDR_RANDOM;
	f->found.addr[0] = 0x55;
	f->found.addr[5] = 0xc0;
	fake_event(f);
	run();
	no_more();
	now_++;
	fake_event(f);
	run();
	if ((e = next(DAEMON_FOUND)) != NULL) {
		ATF_CHECK(memcmp(e->device.id, id, sizeof(id)) == 0);
		ATF_CHECK_EQ(5, (int)e->device.name_len);
	}
	/* A known device is found under its own ID. */
	f->found.addr[0] = 0xa1;
	f->found.addr[1] = 0x01;
	fake_event(f);
	run();
	if ((e = next(DAEMON_FOUND)) != NULL) {
		ATF_CHECK(memcmp(e->device.id, a.id, sizeof(a.id)) == 0);
		ATF_CHECK(e->device.paired);
	}
	/*
	 * The scan ends: found devices outlive it by DAEMON_FOUND_KEEP
	 * seconds (D129), then are gone, both when looked up and from the
	 * table.
	 */
	ATF_CHECK_EQ(0, daemon_scan(D, 11, false));
	ATF_CHECK(!fake.scan_on);
	ev_done(fake.scan_req, 0);
	run();
	check_reply(11, 0);
	now_ += DAEMON_FOUND_KEEP - 1;
	daemon_check(D);
	ATF_CHECK_EQ(0, daemon_pair(D, 12, id, true, true));
	ATF_REQUIRE_EQ(1, fake.npair);
	/* Being paired, it stays past the time; failing, it goes. */
	now_ += 2;
	daemon_check(D);
	ev_done(fake.pair_req, EIO);
	run();
	check_reply(12, EIO);
	ATF_CHECK_EQ(0, daemon_pair(D, 13, id, true, true));
	run();
	check_reply(13, ENOENT);
	ATF_CHECK_EQ(1, fake.npair);
	/* A new scan sees it again: kept as long again after it. */
	ATF_CHECK_EQ(0, daemon_scan(D, 14, true));
	ev_done(fake.scan_req, 0);
	run();
	check_reply(14, 0);
	find_thing();
	run();
	if ((e = next(DAEMON_FOUND)) != NULL)
		memcpy(id, e->device.id, sizeof(id));
	scan_off(15);
	/* Seen by a later scan inside the minute: its time stops. */
	now_ += DAEMON_FOUND_KEEP - 10;
	ATF_CHECK_EQ(0, daemon_scan(D, 16, true));
	ev_done(fake.scan_req, 0);
	run();
	check_reply(16, 0);
	now_++;
	find_thing();
	run();
	if ((e = next(DAEMON_FOUND)) != NULL)
		ATF_CHECK(memcmp(e->device.id, id, sizeof(id)) == 0);
	now_ += DAEMON_FOUND_KEEP + 5;
	daemon_check(D);
	now_++;
	find_thing();
	run();
	if ((e = next(DAEMON_FOUND)) != NULL)
		ATF_CHECK_MSG(memcmp(e->device.id, id, sizeof(id)) == 0,
		    "seen while scanning, it must keep its ID");
	scan_off(17);
	/* Past the minute, looked up before the check runs: gone. */
	now_ += DAEMON_FOUND_KEEP;
	ATF_CHECK_EQ(0, daemon_pair(D, 18, id, true, true));
	run();
	check_reply(18, ENOENT);
	/* And freed by the check: found again, it gets a new ID. */
	daemon_check(D);
	ATF_CHECK_EQ(0, daemon_scan(D, 19, true));
	ev_done(fake.scan_req, 0);
	run();
	check_reply(19, 0);
	find_thing();
	run();
	if ((e = next(DAEMON_FOUND)) != NULL)
		ATF_CHECK_MSG(memcmp(e->device.id, id, sizeof(id)) != 0,
		    "an expired device must leave the table");
	scan_off(20);
	no_more();
	stop();
}

/* Starts a scan and finds one new device; returns its ID. */
static void
find_new(uint8_t b, uint8_t id[DAEMON_ID_SIZE])
{
	const struct daemon_event *e;
	struct engine_event *f;

	ATF_REQUIRE_EQ(0, daemon_scan(D, 1, true));
	ev_done(fake.scan_req, 0);
	f = mk(ENGINE_FOUND, 0);
	f->found.addr_type = ENGINE_ADDR_RANDOM;
	f->found.addr[0] = b;
	f->found.addr[5] = 0xc0;
	f->found.name_len = 8;
	memcpy(f->found.name, "New one!", 8);
	fake_event(f);
	run();
	check_reply(1, 0);
	ATF_REQUIRE((e = next(DAEMON_FOUND)) != NULL);
	memcpy(id, e->device.id, DAEMON_ID_SIZE);
}

static void
ev_keys(uint32_t req, uint32_t dev, uint8_t fill)
{
	struct engine_event *e = mk(ENGINE_KEYS, dev);

	e->req = req;
	e->keys.key.present = true;
	memset(e->keys.key.ltk, fill, ENGINE_KEY_SIZE);
	e->keys.key.size = 16;
	e->keys.key.sc = true;
	e->keys.key.authenticated = false;
	fake_event(e);
}

/* Keys with an identity address, as LE pairing gives them. */
static void
ev_keys_id(uint32_t req, uint32_t dev, uint8_t fill, const uint8_t *addr,
    bool authenticated, bool sc)
{
	struct engine_event *e = mk(ENGINE_KEYS, dev);

	e->req = req;
	e->keys.key.present = true;
	memset(e->keys.key.ltk, fill, ENGINE_KEY_SIZE);
	e->keys.key.size = 16;
	e->keys.key.sc = sc;
	e->keys.key.authenticated = authenticated;
	e->keys.has_id = true;
	e->keys.id_type = ENGINE_ADDR_RANDOM;
	memcpy(e->keys.id_addr, addr, ENGINE_ADDR_SIZE);
	fake_event(e);
}

/* A known device's record, as saved. */
static void
read_rec(const uint8_t *id, struct device_store_device *r)
{
	char name[DEVICE_STORE_NAME_SIZE];
	uint8_t buf[DEVICE_STORE_FILE_MAX];
	ssize_t len;
	int fd;

	file_of(id, name);
	ATF_REQUIRE((fd = openat(dirfd_, name, O_RDONLY)) >= 0);
	ATF_REQUIRE((len = read(fd, buf, sizeof(buf))) > 0);
	close(fd);
	ATF_REQUIRE_EQ(0, device_store_parse((char *)buf, (size_t)len, r,
	    NULL));
}

/* Is the device with address byte b in the reconnect list? */
static bool
listed(uint8_t b)
{
	size_t i;

	for (i = 0; i < fake.nlist; i++)
		if (fake.list[i].addr[0] == b)
			return (true);
	return (false);
}

/* Pairing: agreement given, keys saved before success is told. */
ATF_TC_WITHOUT_HEAD(pairing);
ATF_TC_BODY(pairing, tc)
{
	struct device_store_device a, r;
	const struct daemon_event *e;
	struct daemon_device list[8];
	uint8_t id[DAEMON_ID_SIZE], buf[DEVICE_STORE_FILE_MAX];
	char name[DEVICE_STORE_NAME_SIZE];
	uint32_t n;
	ssize_t len;
	int fd;

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	start();
	find_new(0x66, id);
	ATF_CHECK_EQ(0, daemon_pair(D, 20, id, true, true));
	ATF_REQUIRE_EQ(1, fake.npair);
	ATF_CHECK_EQ(0x66, fake.pair_dev.addr[0]);
	ATF_CHECK_EQ(ENGINE_ADDR_RANDOM, fake.pair_dev.addr_type);
	ATF_CHECK(!fake.pair_dev.key.present);
	ATF_CHECK(fake.pair_can_show);
	n = fake.pair_dev.dev;
	ev(ENGINE_CONNECTED, n);
	fake_event(mk(ENGINE_NEEDS_AGREEMENT, n));	/* another request's */
	{
		struct engine_event *g = mk(ENGINE_NEEDS_AGREEMENT, n);

		g->req = fake.pair_req;
		fake_event(g);
	}
	run();
	ATF_CHECK_EQ(1, fake.nanswer);	/* only the one for this pairing */
	ATF_CHECK_EQ(fake.pair_req, fake.answer_req);
	ATF_CHECK(fake.answer_yes);
	ev_keys(fake.pair_req, n, 0x77);
	ev_keys(fake.pair_req + 100, n, 0x11);	/* not this pairing's */
	ev(ENGINE_SECURED, n);
	ev_done(fake.pair_req, 0);
	file_of(id, name);
	check_req = 20;
	(void)strlcpy(check_file, name, sizeof(check_file));
	run();
	check_reply(20, 0);
	ATF_CHECK_EQ_MSG(1, check_found, "saved before success was told");
	if ((e = next(DAEMON_DEVICE)) != NULL) {
		ATF_CHECK(memcmp(e->device.id, id, sizeof(id)) == 0);
		ATF_CHECK(e->device.paired);
		ATF_CHECK(!e->device.reconnect);	/* not yet (F8) */
	}
	no_more();
	/* What was saved. */
	ATF_REQUIRE((fd = openat(dirfd_, name, O_RDONLY)) >= 0);
	ATF_REQUIRE((len = read(fd, buf, sizeof(buf))) > 0);
	close(fd);
	ATF_REQUIRE_EQ(0, device_store_parse((char *)buf, (size_t)len, &r,
	    NULL));
	ATF_CHECK_EQ(0x66, r.addr[0]);
	ATF_CHECK(r.ltk.have);
	ATF_CHECK_EQ(0x77, r.ltk.key[0]);
	ATF_CHECK_EQ(8, (int)r.name_len);
	ATF_CHECK(!r.reconnect);
	ATF_CHECK(!listed(0x66));
	/* Its HID services set up: an input device, reconnected (F8). */
	ev_service(n, 0, MAP, sizeof(MAP), 2);
	ev(ENGINE_HID_READY, n);
	run();
	if ((e = next(DAEMON_DEVICE)) != NULL)
		ATF_CHECK(e->device.reconnect);
	iE = nE;			/* the abilities' event */
	read_rec(id, &r);
	ATF_CHECK(r.reconnect);
	/* Both devices are reconnected now, and the found one stays. */
	ATF_CHECK_EQ(2, (int)fake.nlist);
	ATF_CHECK_EQ(0, daemon_scan(D, 21, false));
	ev_done(fake.scan_req, 0);
	run();
	check_reply(21, 0);
	ATF_CHECK_EQ(2, (int)daemon_devices(D, list, 8));
	no_more();
	stop();
}

/*
 * F8, settings.md "To begin with": a device paired stays off the reconnect
 * list until its HID services are set up.  Not for a device without them,
 * a failed set-up, or one whose setting the user chose first; a restart
 * before the set-up leaves it off; a device paired again keeps its own.
 */
ATF_TC_WITHOUT_HEAD(reconnect_default);
ATF_TC_BODY(reconnect_default, tc)
{
	struct device_store_device r;
	struct engine_event *f;
	uint8_t id[DAEMON_ID_SIZE], id2[DAEMON_ID_SIZE];
	uint32_t n;

	start();
	/* A sensor: no HID; a set-up that failed; none at all. */
	find_new(0x66, id);
	ATF_CHECK_EQ(0, daemon_pair(D, 20, id, true, true));
	n = fake.pair_dev.dev;
	ev_keys(fake.pair_req, n, 0x77);
	ev(ENGINE_SECURED, n);
	ev_done(fake.pair_req, 0);
	run();
	iE = nE;
	f = mk(ENGINE_HID_READY, n);
	f->error = EIO;
	fake_event(f);
	ev(ENGINE_HID_READY, n);		/* no services */
	run();
	iE = nE;
	read_rec(id, &r);
	ATF_CHECK(!r.reconnect);
	ATF_CHECK(!listed(0x66));
	/* The user's choice comes first: off stays off. */
	ATF_CHECK_EQ(0, daemon_device_set(D, 21, id, NULL, 0, 0));
	run();
	iE = nE;			/* replies and device events */
	ev_service(n, 0, MAP, sizeof(MAP), 2);
	ev(ENGINE_HID_READY, n);
	run();
	iE = nE;
	read_rec(id, &r);
	ATF_CHECK(!r.reconnect);
	ATF_CHECK(!listed(0x66));
	/* A restart before the set-up: off. */
	find_new(0x67, id2);
	ATF_CHECK_EQ(0, daemon_pair(D, 22, id2, true, true));
	n = fake.pair_dev.dev;
	ev_keys(fake.pair_req, n, 0x78);
	ev(ENGINE_SECURED, n);
	ev_done(fake.pair_req, 0);
	run();
	iE = nE;			/* replies and device events */
	stop();
	start();
	iE = nE;
	read_rec(id2, &r);
	ATF_CHECK(!r.reconnect);
	ATF_CHECK(!listed(0x67));
	/* Paired again: its own setting kept, here on. */
	ATF_CHECK_EQ(0, daemon_device_set(D, 23, id2, NULL, 0, 1));
	run();
	iE = nE;			/* replies and device events */
	ATF_CHECK(listed(0x67));
	ATF_CHECK_EQ(0, daemon_pair(D, 24, id2, true, true));
	n = fake.pair_dev.dev;
	ev_keys(fake.pair_req, n, 0x79);
	ev(ENGINE_SECURED, n);
	ev_done(fake.pair_req, 0);
	run();
	iE = nE;			/* replies and device events */
	read_rec(id2, &r);
	ATF_CHECK(r.reconnect);
	ATF_CHECK_EQ(0x79, r.ltk.key[0]);
	stop();
}

/*
 * A pairing whose identity address is a paired device's (K361): its key is
 * replaced by an equal or stronger one, never by a weaker one.
 */
ATF_TC_WITHOUT_HEAD(pairing_identity);
ATF_TC_BODY(pairing_identity, tc)
{
	struct device_store_device a, b, r;
	uint8_t id[DAEMON_ID_SIZE], id2[DAEMON_ID_SIZE], id3[DAEMON_ID_SIZE];
	char name[DEVICE_STORE_NAME_SIZE];

	mkrec(&a, 0xa1, true, true, "Keyboard");
	a.ltk.authenticated = 1;
	preload(&a);
	mkrec(&b, 0xb2, true, true, "Mouse");
	preload(&b);
	start();
	/* Just Works claiming the keyboard, paired with a passkey: no. */
	find_new(0x66, id);
	ATF_CHECK_EQ(0, daemon_pair(D, 20, id, true, true));
	ev_keys_id(fake.pair_req, fake.pair_dev.dev, 0x77, a.addr, false,
	    true);
	ev(ENGINE_SECURED, fake.pair_dev.dev);
	ev_done(fake.pair_req, 0);
	run();
	check_reply(20, EAUTH);
	read_rec(a.id, &r);
	ATF_CHECK_EQ(0x40 + 0xa1, r.ltk.key[0]);
	ATF_CHECK(r.ltk.authenticated);
	file_of(id, name);
	ATF_CHECK(faccessat(dirfd_, name, F_OK, 0) != 0);
	/* Without Secure Connections, claiming the mouse's: no. */
	find_new(0x67, id2);
	ATF_CHECK_EQ(0, daemon_pair(D, 21, id2, true, true));
	ev_keys_id(fake.pair_req, fake.pair_dev.dev, 0x78, b.addr, false,
	    false);
	ev(ENGINE_SECURED, fake.pair_dev.dev);
	ev_done(fake.pair_req, 0);
	run();
	check_reply(21, EAUTH);
	read_rec(b.id, &r);
	ATF_CHECK_EQ(0x40 + 0xb2, r.ltk.key[0]);
	/* As strong as the mouse's: its key is replaced, as after a reset. */
	find_new(0x68, id3);
	ATF_CHECK_EQ(0, daemon_pair(D, 22, id3, true, true));
	ev_keys_id(fake.pair_req, fake.pair_dev.dev, 0x79, b.addr, false,
	    true);
	ev(ENGINE_SECURED, fake.pair_dev.dev);
	ev_done(fake.pair_req, 0);
	run();
	check_reply(22, 0);
	read_rec(b.id, &r);
	ATF_CHECK_EQ(0x79, r.ltk.key[0]);
	stop();
}

/*
 * A pairing started in a found device's last second goes on past the
 * minute (D129): the device is not freed under it, and it is saved.
 */
ATF_TC_WITHOUT_HEAD(found_kept_while_pairing);
ATF_TC_BODY(found_kept_while_pairing, tc)
{
	const struct daemon_event *e;
	uint8_t id[DAEMON_ID_SIZE];
	uint32_t n;

	start();
	find_new(0x66, id);
	scan_off(2);
	now_ += DAEMON_FOUND_KEEP - 1;
	daemon_check(D);
	ATF_CHECK_EQ(0, daemon_pair(D, 3, id, true, true));
	ATF_REQUIRE_EQ(1, fake.npair);
	n = fake.pair_dev.dev;
	now_ += 10;
	daemon_check(D);
	ev(ENGINE_CONNECTED, n);
	ev_keys(fake.pair_req, n, 0x77);
	ev(ENGINE_SECURED, n);
	ev_done(fake.pair_req, 0);
	run();
	check_reply(3, 0);
	/* Other events (the adapter's, from the checks) may come first. */
	while (iE < nE && E[iE].kind != DAEMON_DEVICE)
		iE++;
	if ((e = next(DAEMON_DEVICE)) != NULL) {
		ATF_CHECK(memcmp(e->device.id, id, sizeof(id)) == 0);
		ATF_CHECK(e->device.paired);
	}
	/* Paired, it has a record: no longer a found device to expire. */
	now_ += DAEMON_FOUND_KEEP * 2;
	daemon_check(D);
	ATF_CHECK_EQ(0, daemon_forget(D, 4, id));
	run();
	while (iE < nE && E[iE].kind != DAEMON_REPLY)
		iE++;
	check_reply(4, 0);
	stop();
}

/* Without agreement the engine is told no: needs-confirmation. */
ATF_TC_WITHOUT_HEAD(needs_confirmation);
ATF_TC_BODY(needs_confirmation, tc)
{
	struct engine_event *g;
	uint8_t id[DAEMON_ID_SIZE];
	char name[DEVICE_STORE_NAME_SIZE];

	start();
	find_new(0x66, id);
	ATF_CHECK_EQ(0, daemon_pair(D, 20, id, false, false));
	ATF_CHECK(!fake.pair_can_show);
	g = mk(ENGINE_NEEDS_AGREEMENT, fake.pair_dev.dev);
	g->req = fake.pair_req;
	fake_event(g);
	run();
	ATF_CHECK_EQ(1, fake.nanswer);
	ATF_CHECK(!fake.answer_yes);
	ev_done(fake.pair_req, EPERM);
	run();
	check_reply(20, ENEEDAUTH);
	file_of(id, name);
	ATF_CHECK(faccessat(dirfd_, name, F_OK, 0) != 0);
	/* The user said no on the device: that is not ours. */
	ATF_CHECK_EQ(0, daemon_pair(D, 22, id, true, true));
	ev_done(fake.pair_req, EAUTH);
	run();
	check_reply(22, EAUTH);
	no_more();
	stop();
}

/* A pairing whose keys cannot be saved has failed. */
ATF_TC_WITHOUT_HEAD(pairing_not_saved);
ATF_TC_BODY(pairing_not_saved, tc)
{
	struct daemon_device list[8];
	uint8_t id[DAEMON_ID_SIZE];
	int before;

	if (geteuid() == 0)
		atf_tc_skip("root writes to a read-only directory");
	start();
	find_new(0x66, id);
	before = fake.nreconnect;
	ATF_CHECK_EQ(0, daemon_pair(D, 20, id, true, true));
	ev_keys(fake.pair_req, fake.pair_dev.dev, 0x77);
	ev(ENGINE_SECURED, fake.pair_dev.dev);
	ev_done(fake.pair_req, 0);
	ATF_REQUIRE_EQ(0, fchmod(dirfd_, 0500));
	run();
	ATF_REQUIRE_EQ(0, fchmod(dirfd_, 0700));
	check_reply(20, EACCES);
	ATF_CHECK_EQ(0, (int)daemon_devices(D, list, 8));
	ATF_CHECK_EQ(before, fake.nreconnect);
	/* No HID for a device that is not known. */
	ev_service(fake.pair_dev.dev, 0, MAP, sizeof(MAP), 2);
	ev(ENGINE_HID_READY, fake.pair_dev.dev);
	run();
	ATF_CHECK_EQ(0, ncreate);
	/* Done without keys is not success either. */
	ATF_CHECK_EQ(0, daemon_pair(D, 21, id, true, true));
	ev_done(fake.pair_req, 0);
	run();
	check_reply(21, EPROTO);
	no_more();
	stop();
}

/* One pairing at a time; questions; cancelling; refusals by the engine. */
ATF_TC_WITHOUT_HEAD(pairing_requests);
ATF_TC_BODY(pairing_requests, tc)
{
	const struct daemon_event *e;
	struct engine_event *q;
	uint8_t id[DAEMON_ID_SIZE], other[DAEMON_ID_SIZE];
	int answers;

	start();
	find_new(0x66, id);
	ATF_CHECK_EQ(0, daemon_pair(D, 20, id, true, true));
	ATF_CHECK_EQ(0, daemon_pair(D, 21, id, true, true));
	ATF_CHECK_EQ(1, fake.npair);
	ATF_CHECK_EQ(0, nE - iE);	/* nothing from inside a call */
	memset(other, 0x99, sizeof(other));
	ATF_CHECK_EQ(0, daemon_forget(D, 22, id));
	run();
	check_reply(21, EBUSY);
	check_reply(22, ENOENT);	/* not known: only found */
	q = mk(ENGINE_QUESTION, fake.pair_dev.dev);
	q->req = fake.pair_req;
	q->question = ENGINE_Q_SHOW_CODE;
	q->code = 42917;
	q->seconds = 25;
	fake_event(q);
	run();
	if ((e = next(DAEMON_QUESTION)) != NULL) {
		ATF_CHECK_EQ(20, e->req);
		ATF_CHECK_EQ(ENGINE_Q_SHOW_CODE, e->question);
		ATF_CHECK_EQ(42917, e->code);
		ATF_CHECK_EQ(25, e->seconds);
	}
	/* Questions and agreement of other requests are not ours. */
	answers = fake.nanswer;
	q->req = fake.pair_req + 100;
	fake_event(q);
	q = mk(ENGINE_NEEDS_AGREEMENT, fake.pair_dev.dev);
	q->req = fake.pair_req + 100;
	fake_event(q);
	run();
	ATF_CHECK_EQ(answers, fake.nanswer);
	ATF_CHECK_EQ(ENOENT, daemon_cancel(D, 99));
	ATF_CHECK_EQ(0, daemon_cancel(D, 20));
	ATF_CHECK_EQ(fake.pair_req, fake.cancel_req);
	ev_done(fake.pair_req, ECANCELED);
	run();
	check_reply(20, ECANCELED);
	/* The engine refuses: the call says so, and nothing follows. */
	fake.pair_error = EINVAL;
	ATF_CHECK_EQ(EINVAL, daemon_pair(D, 23, id, true, true));
	fake.pair_error = 0;
	ATF_CHECK_EQ(0, daemon_pair(D, 24, other, true, true));
	run();
	check_reply(24, ENOENT);
	ATF_CHECK_EQ(0, daemon_pair(D, 25, id, true, true));
	ev_done(fake.pair_req, ENOTCONN);
	run();
	check_reply(25, ENOTCONN);
	no_more();
	stop();
}

/* A refused key is kept, and the device is not reconnected for now. */
ATF_TC_WITHOUT_HEAD(key_refused);
ATF_TC_BODY(key_refused, tc)
{
	struct device_store_device a;
	const struct daemon_event *e;
	char name[DEVICE_STORE_NAME_SIZE];

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	start();
	ev(ENGINE_KEY_REFUSED, num_of(0xa1));
	run();
	if ((e = next(DAEMON_DEVICE)) != NULL) {
		ATF_CHECK_EQ(DAEMON_W_KEY_REFUSED, e->warning);
		ATF_CHECK(e->device.key_refused);
		ATF_CHECK(e->device.paired);
	}
	ATF_CHECK_EQ(2, fake.nreconnect);
	ATF_CHECK_EQ(0, (int)fake.nlist);
	file_of(a.id, name);
	ATF_CHECK(faccessat(dirfd_, name, F_OK, 0) == 0);
	no_more();
	stop();
}

/*
 * A Classic device refusing its key (task G9b), then connecting with it:
 * its links are secured before ENGINE_CONNECTED, so the refusal clears.
 */
ATF_TC_WITHOUT_HEAD(key_refused_classic);
ATF_TC_BODY(key_refused_classic, tc)
{
	struct device_store_device a;
	const struct daemon_event *e;
	struct sdp_hid h;
	uint8_t map[4] = { 0x05, 0x01, 0x09, 0x05 };

	memset(&h, 0, sizeof(h));
	h.control_psm = 0x0011;
	h.interrupt_psm = 0x0013;
	h.virtual_cable = h.reconnect_initiate = h.battery_power = -1;
	h.normally_connectable = h.boot_device = -1;
	h.descriptor = map;
	h.descriptor_len = sizeof(map);
	mkrec(&a, 0xd1, true, false, "DualSense");
	a.transport = DEVICE_STORE_CLASSIC;
	a.addr_type = DEVICE_STORE_ADDR_PUBLIC;
	a.addr[5] = 0x00;
	memset(&a.ltk, 0, sizeof(a.ltk));
	a.link.have = 1;
	memset(a.link.key, 0x5a, sizeof(a.link.key));
	preload(&a);
	start();
	ev(ENGINE_KEY_REFUSED, 1);		/* the only device: 1 */
	run();
	if ((e = next(DAEMON_DEVICE)) != NULL) {
		ATF_CHECK_EQ(DAEMON_W_KEY_REFUSED, e->warning);
		ATF_CHECK(e->device.key_refused);
	}
	fake.classic_sdp_len = sdp_hid_save(&h, fake.classic_sdp,
	    sizeof(fake.classic_sdp));
	ATF_REQUIRE(fake.classic_sdp_len > 0);
	ev(ENGINE_CONNECTED, 1);
	run();
	if ((e = next(DAEMON_DEVICE)) != NULL) {
		ATF_CHECK_EQ(DAEMON_W_NONE, e->warning);
		ATF_CHECK(!e->device.key_refused);
		ATF_CHECK(e->device.connected);
	}
	stop();
}

/*
 * Forgetting: the file, the reconnect list and the input device go, and
 * the link is let go (K148).
 */
ATF_TC_WITHOUT_HEAD(forgetting);
ATF_TC_BODY(forgetting, tc)
{
	struct device_store_device a;
	const struct daemon_event *e;
	char name[DEVICE_STORE_NAME_SIZE];
	uint32_t n;

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	start();
	n = mouse_ready(0xa1);
	ATF_CHECK_EQ(1, daemon_inputs(D, a.id));
	ATF_CHECK_EQ(0, daemon_forget(D, 30, a.id));
	ATF_CHECK_EQ(0, nE - iE);
	run();
	if ((e = next(DAEMON_DEVICE)) != NULL) {
		ATF_CHECK(e->removed);
		ATF_CHECK(memcmp(e->device.id, a.id, sizeof(a.id)) == 0);
	}
	check_reply(30, 0);
	ATF_CHECK_EQ(-1, daemon_inputs(D, a.id));
	ATF_CHECK(send(FB[0].peer, "x", 1, 0) < 0);	/* closed */
	file_of(a.id, name);
	ATF_CHECK(faccessat(dirfd_, name, F_OK, 0) != 0);
	ATF_CHECK_EQ(0, (int)fake.nlist);
	ATF_CHECK_EQ(1, fake.ndisconnect);
	ATF_CHECK_EQ(n, fake.disconnect_dev);
	ev_done(fake.disconnect_req, 0);
	run();
	no_more();
	ATF_CHECK_EQ(0, daemon_forget(D, 31, a.id));
	run();
	check_reply(31, ENOENT);
	/* Its link's later events are not a device's any more. */
	ev_report(n, 0, "\x01\x02", 2);
	ev(ENGINE_DISCONNECTED, n);
	run();
	no_more();
	stop();
}

/* A mouse: its input device, reports in, output reports out. */
ATF_TC_WITHOUT_HEAD(hid_mouse);
ATF_TC_BODY(hid_mouse, tc)
{
	struct device_store_device a, r;
	char want[HID_DEVICE_ID_SIZE], name[DEVICE_STORE_NAME_SIZE];
	uint8_t buf[DEVICE_STORE_FILE_MAX];
	uint32_t n;
	ssize_t len;
	int fd;

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	start();
	n = mouse_ready(0xa1);
	ATF_REQUIRE_EQ(1, ncreate);
	ATF_CHECK_STREQ("Mouse", FB[0].name);
	id_text(0xa1, 0, want, sizeof(want));
	ATF_CHECK_STREQ(want, FB[0].id);
	ATF_CHECK_EQ(sizeof(MAP), FB[0].desc_len);
	ATF_CHECK(memcmp(FB[0].desc, MAP, sizeof(MAP)) == 0);
	ATF_CHECK(FB[0].has_vendor);
	ATF_CHECK_EQ(0x1234, FB[0].vendor);
	ATF_CHECK_EQ(0x5678, FB[0].product);
	ATF_CHECK_EQ(0x0100, FB[0].version);
	ATF_CHECK_EQ(1, daemon_inputs(D, a.id));
	/* An input report, as the engine gives it. */
	ev_report(n, 0, "\x01\x05\xfb", 3);
	ev_report(n, 1, "\x01\x00", 2);		/* no such service */
	run();
	ATF_CHECK_EQ(3, fb_report(&FB[0], buf, sizeof(buf)));
	ATF_CHECK(memcmp(buf, "\x01\x05\xfb", 3) == 0);
	ATF_CHECK_EQ(-1, fb_report(&FB[0], buf, sizeof(buf)));
	/* The kernel's output report goes to the device. */
	fb_record(&FB[0], BTHID_OP_READY, 0, 0, NULL, 0);
	fb_record(&FB[0], BTHID_OP_OUTPUT, 0, 0, "\x02\x01", 2);
	run();
	ATF_REQUIRE_EQ(1, fake.nsend);
	ATF_CHECK_EQ(n, fake.send[0].dev);
	ATF_CHECK_EQ(0, fake.send[0].index);
	ATF_CHECK_EQ(2, (int)fake.send[0].len);
	ATF_CHECK(memcmp(fake.send[0].data, "\x02\x01", 2) == 0);
	/* Vendor numbers issued by USB are saved with the device. */
	file_of(a.id, name);
	ATF_REQUIRE((fd = openat(dirfd_, name, O_RDONLY)) >= 0);
	ATF_REQUIRE((len = read(fd, buf, sizeof(buf))) > 0);
	close(fd);
	ATF_REQUIRE_EQ(0, device_store_parse((char *)buf, (size_t)len, &r,
	    NULL));
	ATF_CHECK(r.have_hid);
	ATF_CHECK_EQ(0x1234, r.hid_vendor);
	ATF_CHECK(r.ltk.have);
	no_more();
	stop();
	ATF_CHECK(send(FB[0].peer, "x", 1, 0) < 0);	/* closed at exit */
}

/*
 * Task E7 (D125, part 4): reports of every length go to the input device
 * whole; a length beyond the data, another service or another device
 * write nothing; and the mouse is still served.
 */
ATF_TC_WITHOUT_HEAD(hid_report_lengths);
ATF_TC_BODY(hid_report_lengths, tc)
{
	struct device_store_device a;
	struct engine_event *e;
	uint8_t data[ENGINE_HID_MAX], buf[ENGINE_HID_MAX + 8];
	uint32_t n;
	size_t len, i;

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	start();
	n = mouse_ready(0xa1);
	ATF_REQUIRE_EQ(1, ncreate);
	for (i = 0; i < sizeof(data); i++)
		data[i] = (uint8_t)(i * 7 + 1);
	for (len = 0; len <= ENGINE_HID_MAX; len++) {
		ev_report(n, 0, data, len);
		run();
		if (len == 0) {
			ATF_CHECK_EQ(-1, fb_report(&FB[0], buf, sizeof(buf)));
			continue;
		}
		ATF_CHECK_EQ_MSG((ssize_t)len, fb_report(&FB[0], buf,
		    sizeof(buf)), "length %zu", len);
		ATF_CHECK(memcmp(buf, data, len) == 0);
	}
	e = mk(ENGINE_HID_REPORT, n);
	e->report.len = ENGINE_HID_MAX + 1;
	memcpy(e->report.data, data, sizeof(data));
	fake_event(e);
	e = mk(ENGINE_HID_REPORT, n);
	e->report.len = UINT16_MAX;
	memcpy(e->report.data, data, sizeof(data));
	fake_event(e);
	ev_report(n, -1, data, 3);
	ev_report(n, 1, data, 3);
	ev_report(n, 1000, data, 3);
	ev_report(n + 100, 0, data, 3);
	run();
	ATF_CHECK_EQ(-1, fb_report(&FB[0], buf, sizeof(buf)));
	ev_report(n, 0, "\x01\x05\xfb", 3);
	run();
	ATF_CHECK_EQ(3, fb_report(&FB[0], buf, sizeof(buf)));
	no_more();
	stop();
}

/* Asleep and back: the same input device, its link down and up. */
ATF_TC_WITHOUT_HEAD(hid_sleep);
ATF_TC_BODY(hid_sleep, tc)
{
	struct device_store_device a;
	const struct daemon_event *e;
	uint32_t n;

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	start();
	n = mouse_ready(0xa1);
	fb_record(&FB[0], BTHID_OP_READY, 0, 0, NULL, 0);
	fb_record(&FB[0], BTHID_OP_OUTPUT, 0, 0, "\x02\x01", 2);
	ev(ENGINE_DISCONNECTED, n);
	run();
	if ((e = next(DAEMON_DEVICE)) != NULL)
		ATF_CHECK(!e->device.connected);
	ATF_REQUIRE_EQ(1, FB[0].nlink);
	ATF_CHECK_EQ(0, FB[0].link[0]);
	ATF_CHECK_EQ(1, daemon_inputs(D, a.id));
	ATF_CHECK_EQ(1, fake.nsend);
	/* While asleep, the newest output report is kept, not sent. */
	fb_record(&FB[0], BTHID_OP_OUTPUT, 0, 0, "\x02\x03", 2);
	fb_record(&FB[0], BTHID_OP_OUTPUT, 0, 0, "\x02\x04", 2);
	run();
	ATF_CHECK_EQ(1, fake.nsend);
	/* Back with the same descriptor. */
	(void)mouse_ready(0xa1);
	ATF_CHECK_EQ(1, ncreate);
	ATF_REQUIRE_EQ(2, FB[0].nlink);
	ATF_CHECK_EQ(1, FB[0].link[1]);
	ATF_REQUIRE_EQ(2, fake.nsend);
	ATF_CHECK(memcmp(fake.send[1].data, "\x02\x04", 2) == 0);
	/* Back with another descriptor: made again. */
	ev(ENGINE_DISCONNECTED, n);
	ev(ENGINE_CONNECTED, n);
	ev(ENGINE_SECURED, n);
	ev_service(n, 0, MAP3, sizeof(MAP3), 2);
	ev(ENGINE_HID_READY, n);
	run();
	(void)next(DAEMON_DEVICE);
	(void)next(DAEMON_DEVICE);
	ATF_CHECK_EQ(2, ncreate);
	ATF_CHECK_EQ(1, daemon_inputs(D, a.id));
	ATF_CHECK(send(FB[0].peer, "x", 1, 0) < 0);
	ATF_CHECK(memcmp(FB[1].desc, MAP3, sizeof(MAP3)) == 0);
	/* Dropped before the kernel said READY: made again next time. */
	ev(ENGINE_DISCONNECTED, n);
	run();
	(void)next(DAEMON_DEVICE);
	ATF_CHECK_EQ(0, daemon_inputs(D, a.id));
	(void)mouse_ready(0xa1);
	ATF_CHECK_EQ(3, ncreate);
	no_more();
	stop();
}

/* A keyboard with report ID 1 and a gamepad with report ID 2 (F3a). */
static const uint8_t MAP_KG[] = {
	0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x85, 0x01,
	0x05, 0x07, 0x19, 0xe0, 0x29, 0xe7, 0x15, 0x00, 0x25, 0x01,
	0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
	0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x25, 0x65,
	0x19, 0x00, 0x29, 0x65, 0x81, 0x00, 0xc0,
	0x05, 0x01, 0x09, 0x05, 0xa1, 0x01, 0x85, 0x02,
	0x09, 0x39, 0x15, 0x00, 0x25, 0x07, 0x75, 0x04, 0x95, 0x01,
	0x81, 0x42, 0x81, 0x01,
	0x09, 0x30, 0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x01,
	0x81, 0x02, 0xc0,
};
/* Its Report Count of 256 cannot be laid out by libusbhid (D141). */
static const uint8_t MAP_256[] = {
	0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x05, 0x07,
	0x19, 0x00, 0x29, 0xff, 0x15, 0x00, 0x25, 0x01,
	0x75, 0x01, 0x96, 0x00, 0x01, 0x81, 0x02, 0xc0,
};

static uint32_t
ready_with(uint8_t b, const uint8_t *map, size_t len)
{
	uint32_t n = num_of(b);

	ev(ENGINE_CONNECTED, n);
	ev(ENGINE_SECURED, n);
	ev_service(n, 0, map, len, 2);
	ev(ENGINE_HID_READY, n);
	run();
	iE = nE;
	return (n);
}

/*
 * Task F3a, bthid.md section 6 and test 8: on a drop, what is held is
 * let go before the link is set down, one report for each report ID
 * that held something; the stick stays where it was; nothing is written
 * again on the next drop; a map libusbhid cannot lay out releases
 * nothing.
 */
ATF_TC_WITHOUT_HEAD(hid_release);
ATF_TC_BODY(hid_release, tc)
{
	struct device_store_device a;
	uint8_t buf[ENGINE_HID_MAX];
	uint32_t n;

	mkrec(&a, 0xa1, true, true, "Keyboard");
	preload(&a);
	start();
	n = ready_with(0xa1, MAP_KG, sizeof(MAP_KG));
	ATF_REQUIRE_EQ(1, ncreate);
	fb_record(&FB[0], BTHID_OP_READY, 0, 0, NULL, 0);
	run();
	/* Shift and A held; the hat pressed and the stick to one side. */
	ev_report(n, 0, "\x01\x02\x04\x00\x00\x00\x00\x00", 8);
	ev_report(n, 0, "\x02\x03\xe0", 3);
	run();
	ATF_CHECK_EQ(8, fb_report(&FB[0], buf, sizeof(buf)));
	ATF_CHECK_EQ(3, fb_report(&FB[0], buf, sizeof(buf)));
	ev(ENGINE_DISCONNECTED, n);
	run();
	(void)next(DAEMON_DEVICE);
	ATF_REQUIRE_EQ(1, FB[0].nlink);
	ATF_CHECK_EQ(0, FB[0].link[0]);
	ATF_CHECK_MSG(FB[0].queued_at_down > 0,
	    "release written after the link was set down");
	ATF_REQUIRE_EQ(8, fb_report(&FB[0], buf, sizeof(buf)));
	ATF_CHECK(memcmp(buf, "\x01\x00\x00\x00\x00\x00\x00\x00", 8) == 0);
	ATF_REQUIRE_EQ(3, fb_report(&FB[0], buf, sizeof(buf)));
	ATF_CHECK(memcmp(buf, "\x02\x08\xe0", 3) == 0);
	ATF_CHECK_EQ(-1, fb_report(&FB[0], buf, sizeof(buf)));
	/* Back, nothing pressed since: the next drop writes nothing. */
	(void)ready_with(0xa1, MAP_KG, sizeof(MAP_KG));
	ATF_CHECK_EQ(1, ncreate);
	ev(ENGINE_DISCONNECTED, n);
	run();
	(void)next(DAEMON_DEVICE);
	ATF_CHECK_EQ(3, FB[0].nlink);
	ATF_CHECK_EQ(-1, fb_report(&FB[0], buf, sizeof(buf)));
	/* Only the report ID that held something is written. */
	(void)ready_with(0xa1, MAP_KG, sizeof(MAP_KG));
	ev_report(n, 0, "\x01\x00\x05\x00\x00\x00\x00\x00", 8);
	run();
	ATF_CHECK_EQ(8, fb_report(&FB[0], buf, sizeof(buf)));
	ev(ENGINE_DISCONNECTED, n);
	run();
	(void)next(DAEMON_DEVICE);
	ATF_REQUIRE_EQ(8, fb_report(&FB[0], buf, sizeof(buf)));
	ATF_CHECK(memcmp(buf, "\x01\x00\x00\x00\x00\x00\x00\x00", 8) == 0);
	ATF_CHECK_EQ(-1, fb_report(&FB[0], buf, sizeof(buf)));
	no_more();
	stop();
}

/*
 * Task F3b (D144): a known device's abilities, from its Report Maps,
 * told and saved when they differ; abilities-changed only when a saved
 * set gains one.
 */
static const uint8_t MAP_K[] = {	/* a keyboard only */
	0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x85, 0x01,
	0x05, 0x07, 0x19, 0xe0, 0x29, 0xe7, 0x15, 0x00, 0x25, 0x01,
	0x75, 0x01, 0x95, 0x08, 0x81, 0x02, 0xc0,
};

static const uint8_t MAP_V[] = {	/* a vendor page only */
	0x06, 0x00, 0xff, 0x09, 0x01, 0xa1, 0x01, 0x15, 0x00, 0x26, 0xff,
	0x00, 0x75, 0x08, 0x95, 0x01, 0x81, 0x02, 0xc0,
};

/* The device events since the last look: how many, and the last one. */
static int
device_events(const struct daemon_event **last)
{
	int n = 0;

	*last = NULL;
	for (; iE < nE; iE++)
		if (E[iE].kind == DAEMON_DEVICE) {
			n++;
			*last = &E[iE];
		}
	return (n);
}

static void
connect_with(uint32_t n, const uint8_t *map, size_t len)
{
	ev(ENGINE_CONNECTED, n);
	ev(ENGINE_SECURED, n);
	ev_service(n, 0, map, len, 2);
	ev(ENGINE_HID_READY, n);
	run();
}

ATF_TC_WITHOUT_HEAD(hid_abilities);
ATF_TC_BODY(hid_abilities, tc)
{
	struct device_store_device a, r;
	const struct daemon_event *e;
	uint32_t n;

	mkrec(&a, 0xa1, true, true, "Keyboard");
	preload(&a);
	start();
	n = num_of(0xa1);
	/* The first time: told, saved, no warning. */
	connect_with(n, MAP_KG, sizeof(MAP_KG));
	ATF_CHECK_EQ(2, device_events(&e));	/* connected, abilities */
	if (e != NULL) {
		ATF_CHECK_STREQ("keyboard,gamepad", e->device.abilities);
		ATF_CHECK_EQ(DAEMON_W_NONE, e->warning);
	}
	read_rec(a.id, &r);
	ATF_CHECK_STREQ("keyboard,gamepad", r.abilities);
	/* The same again: nothing new. */
	ev(ENGINE_DISCONNECTED, n);
	run();
	(void)device_events(&e);
	connect_with(n, MAP_KG, sizeof(MAP_KG));
	ATF_CHECK_EQ(1, device_events(&e));	/* connected only */
	/* One lost: told and saved, no warning. */
	ev(ENGINE_DISCONNECTED, n);
	run();
	(void)device_events(&e);
	connect_with(n, MAP_K, sizeof(MAP_K));
	ATF_CHECK_EQ(2, device_events(&e));
	if (e != NULL) {
		ATF_CHECK_STREQ("keyboard", e->device.abilities);
		ATF_CHECK_EQ(DAEMON_W_NONE, e->warning);
	}
	read_rec(a.id, &r);
	ATF_CHECK_STREQ("keyboard", r.abilities);
	/* One gained: abilities-changed. */
	ev(ENGINE_DISCONNECTED, n);
	run();
	(void)device_events(&e);
	connect_with(n, MAP_KG, sizeof(MAP_KG));
	ATF_CHECK_EQ(2, device_events(&e));
	if (e != NULL) {
		ATF_CHECK_STREQ("keyboard,gamepad", e->device.abilities);
		ATF_CHECK_EQ(DAEMON_W_ABILITIES_CHANGED, e->warning);
	}
	read_rec(a.id, &r);
	ATF_CHECK_STREQ("keyboard,gamepad", r.abilities);
	/* MAP is a mouse's: pointer gained, the others lost. */
	ev(ENGINE_DISCONNECTED, n);
	run();
	(void)device_events(&e);
	connect_with(n, MAP, sizeof(MAP));
	ATF_CHECK_EQ(2, device_events(&e));
	if (e != NULL) {
		ATF_CHECK_STREQ("pointer", e->device.abilities);
		ATF_CHECK_EQ(DAEMON_W_ABILITIES_CHANGED, e->warning);
	}
	/* A vendor collection only: saved as none, no warning. */
	ev(ENGINE_DISCONNECTED, n);
	run();
	(void)device_events(&e);
	connect_with(n, MAP_V, sizeof(MAP_V));
	ATF_CHECK_EQ(2, device_events(&e));
	if (e != NULL) {
		ATF_CHECK_STREQ("", e->device.abilities);
		ATF_CHECK_EQ(DAEMON_W_NONE, e->warning);
	}
	read_rec(a.id, &r);
	ATF_CHECK_STREQ("", r.abilities);
	stop();
}

/* run(), with what the daemon logs (stderr, in tests) into out. */
static void
run_logged(char *out, size_t size)
{
	ssize_t n;
	int fd, saved;

	fflush(stderr);
	ATF_REQUIRE((fd = open("log.txt", O_RDWR | O_CREAT | O_TRUNC,
	    0600)) >= 0);
	ATF_REQUIRE((saved = dup(STDERR_FILENO)) >= 0);
	ATF_REQUIRE(dup2(fd, STDERR_FILENO) >= 0);
	run();
	fflush(stderr);
	ATF_REQUIRE(dup2(saved, STDERR_FILENO) >= 0);
	close(saved);
	n = pread(fd, out, size - 1, 0);
	close(fd);
	out[n > 0 ? n : 0] = '\0';
}

/*
 * Task F4a (D146): one line for each link, from its LE Connection
 * Complete to encryption and on to the HID services read, on a clock
 * that only goes forward.
 */
ATF_TC_WITHOUT_HEAD(ready_time);
ATF_TC_BODY(ready_time, tc)
{
	struct device_store_device a;
	char log[2048];
	uint32_t n;

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	start();
	clock_ms_fn = fms;
	n = num_of(0xa1);
	now_ms_ = 5000;
	ev(ENGINE_CONNECTED, n);
	run();
	now_ms_ = 5120;
	ev(ENGINE_SECURED, n);
	run();
	now_ms_ = 5412;
	ev_service(n, 0, MAP, sizeof(MAP), 2);
	ev(ENGINE_HID_READY, n);
	run_logged(log, sizeof(log));
	ATF_CHECK_MSG(strstr(log, "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1: usable "
	    "412 ms after its link came up: encrypted in 120 ms, HID services "
	    "read in 292 ms") != NULL, "%s", log);
	/* The next link is timed afresh. */
	ev(ENGINE_DISCONNECTED, n);
	run();
	now_ms_ = 90000;
	ev(ENGINE_CONNECTED, n);
	run();
	now_ms_ = 90040;
	ev(ENGINE_SECURED, n);
	ev(ENGINE_SECURED, n);	/* again: the first one counts */
	run();
	now_ms_ = 90100;
	ev_service(n, 0, MAP, sizeof(MAP), 2);
	ev(ENGINE_HID_READY, n);
	run_logged(log, sizeof(log));
	ATF_CHECK_MSG(strstr(log, "usable 100 ms after its link came up: "
	    "encrypted in 40 ms, HID services read in 60 ms") != NULL, "%s",
	    log);
	/* A failed setup is not timed. */
	ev(ENGINE_DISCONNECTED, n);
	run();
	ev(ENGINE_CONNECTED, n);
	ev(ENGINE_SECURED, n);
	run();
	{
		struct engine_event *e = mk(ENGINE_HID_READY, n);

		e->error = EIO;
		fake_event(e);
	}
	run_logged(log, sizeof(log));
	ATF_CHECK_MSG(strstr(log, "usable") == NULL, "%s", log);
	stop();
}

/* A found device advertising an Appearance (Assigned Numbers 2.6.3). */
static void
find_app(uint8_t b, bool has, uint16_t app, uint8_t id[DAEMON_ID_SIZE])
{
	const struct daemon_event *e;
	struct engine_event *f;

	ATF_REQUIRE_EQ(0, daemon_scan(D, 1, true));
	ev_done(fake.scan_req, 0);
	f = mk(ENGINE_FOUND, 0);
	f->found.addr_type = ENGINE_ADDR_RANDOM;
	f->found.addr[0] = b;
	f->found.addr[5] = 0xc0;
	f->found.has_appearance = has;
	f->found.appearance = app;
	f->found.name_len = 3;
	memcpy(f->found.name, "Dev", 3);
	fake_event(f);
	run();
	check_reply(1, 0);
	ATF_REQUIRE((e = next(DAEMON_FOUND)) != NULL);
	memcpy(id, e->device.id, DAEMON_ID_SIZE);
	ATF_REQUIRE_EQ(0, daemon_scan(D, 2, false));
	ev_done(fake.scan_req, 0);
	run();
	check_reply(2, 0);
}

/* Pairs it, with a show-code question if asked: the reply's warning. */
static enum daemon_warning
pair_one(uint32_t req, const uint8_t id[DAEMON_ID_SIZE], bool code)
{
	enum daemon_warning w = DAEMON_W_NONE;
	struct engine_event *q;
	uint32_t n;

	ATF_REQUIRE_EQ(0, daemon_pair(D, req, id, true, true));
	n = fake.pair_dev.dev;
	ev(ENGINE_CONNECTED, n);
	if (code) {
		q = mk(ENGINE_QUESTION, n);
		q->req = fake.pair_req;
		q->question = ENGINE_Q_SHOW_CODE;
		q->code = 42917;
		q->seconds = 25;
		fake_event(q);
	}
	ev_keys(fake.pair_req, n, 0x77);
	ev(ENGINE_SECURED, n);
	ev_done(fake.pair_req, 0);
	run();
	for (; iE < nE; iE++)
		if (E[iE].kind == DAEMON_REPLY && E[iE].req == req) {
			ATF_CHECK_EQ(0, E[iE].error);
			w = E[iE].warning;
		}
	return (w);
}

/*
 * keyboard-without-code (D144, K258): an advertised keyboard paired
 * without a code is warned of; with one, or a mouse, or a device that
 * advertised nothing, is not.  The advertised kind is saved.
 */
/* A cache file in the adapter's directory, as the daemon would save it. */
static void
put_cache(const uint8_t *id, const char *text, mode_t mode)
{
	char name[DEVICE_STORE_NAME_SIZE], path[64 + DEVICE_STORE_NAME_SIZE];
	int fd;

	if (mkdir(DIR_NAME, 0700) != 0)
		ATF_REQUIRE_EQ(EEXIST, errno);
	device_store_file(id, ".cache", name);
	(void)snprintf(path, sizeof(path), "%s/%s", DIR_NAME, name);
	ATF_REQUIRE((fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, mode)) >=
	    0);
	ATF_REQUIRE(fchmod(fd, mode) == 0);
	ATF_REQUIRE_EQ((ssize_t)strlen(text), write(fd, text, strlen(text)));
	close(fd);
}

/* The cache file's bytes as a string, "" if there is none. */
static const char *
got_cache(const uint8_t *id)
{
	static char buf[64];
	char name[DEVICE_STORE_NAME_SIZE];
	ssize_t n;
	int fd;

	device_store_file(id, ".cache", name);
	if ((fd = openat(dirfd_, name, O_RDONLY)) < 0)
		return ("");
	n = read(fd, buf, sizeof(buf) - 1);
	close(fd);
	buf[n > 0 ? n : 0] = '\0';
	return (buf);
}

static const char *
fake_cache(uint32_t dev)
{
	static char buf[ENGINE_CACHE_MAX + 1];
	size_t n;

	n = le_cache_get(NULL, dev, (uint8_t *)buf);
	buf[n] = '\0';
	return (buf);
}

static const char *
got_sdp(const uint8_t *id)
{
	static char buf[64];
	char name[DEVICE_STORE_NAME_SIZE + 8];
	ssize_t n;
	int fd;

	device_store_file(id, ".sdp", name);
	if ((fd = openat(dirfd_, name, O_RDONLY)) < 0)
		return ("");
	n = read(fd, buf, sizeof(buf) - 1);
	close(fd);
	buf[n > 0 ? n : 0] = '\0';
	return (buf);
}

static void
got_rec(const uint8_t *id, struct device_store_device *r)
{
	char name[DEVICE_STORE_NAME_SIZE + 8];
	char buf[4096];
	ssize_t len;
	int fd;

	file_of(id, name);
	ATF_REQUIRE((fd = openat(dirfd_, name, O_RDONLY)) >= 0);
	ATF_REQUIRE((len = read(fd, buf, sizeof(buf))) > 0);
	close(fd);
	ATF_REQUIRE_EQ(0, device_store_parse(buf, (size_t)len, r, NULL));
}

/*
 * Task G7b part 4a: the Classic engine given the adapter's address;
 * ENGINE_SDP saves the record as "<id>.sdp", and vendor numbers issued
 * by USB in the device file; nothing for errors, unpaired devices, or
 * numbers issued by the SIG.
 */
ATF_TC_WITHOUT_HEAD(classic_sdp);
ATF_TC_BODY(classic_sdp, tc)
{
	struct device_store_device a, b, r;
	struct engine_event *e;
	uint32_t n;

	mkrec(&a, 0xa1, true, true, "DualSense");
	mkrec(&b, 0xb1, false, false, "Unpaired");
	preload(&a);
	preload(&b);
	start();
	ATF_CHECK_EQ(1, fake.nclassic_local);
	ATF_CHECK(memcmp(fake.classic_local, fake.addr, 6) == 0);
	n = num_of(0xa1);
	/* An error: nothing saved */
	memcpy(fake.classic_sdp, "first", 5);
	fake.classic_sdp_len = 5;
	fake.classic_pnp = (struct engine_pnp){ true, 2, 0x054c, 0x0ce6,
	    0x0100 };
	e = mk(ENGINE_SDP, n);
	e->error = ETIMEDOUT;
	fake_event(e);
	run();
	ATF_CHECK_STREQ("", got_sdp(a.id));
	got_rec(a.id, &r);
	ATF_CHECK(!r.have_hid);
	/* Read: saved, with USB's numbers */
	ev(ENGINE_SDP, n);
	run();
	ATF_CHECK_STREQ("first", got_sdp(a.id));
	got_rec(a.id, &r);
	ATF_CHECK(r.have_hid);
	ATF_CHECK_EQ(0x054c, r.hid_vendor);
	ATF_CHECK_EQ(0x0ce6, r.hid_product);
	ATF_CHECK_EQ(0x0100, r.hid_version);
	ATF_CHECK(r.ltk.have);			/* the rest kept */
	/* Read again, numbers issued by the SIG: the record only */
	memcpy(fake.classic_sdp, "second", 6);
	fake.classic_sdp_len = 6;
	fake.classic_pnp.source = 1;
	fake.classic_pnp.vendor = 0x0001;
	ev(ENGINE_SDP, n);
	run();
	ATF_CHECK_STREQ("second", got_sdp(a.id));
	got_rec(a.id, &r);
	ATF_CHECK_EQ(0x054c, r.hid_vendor);
	/* No record held by the engine: nothing changed */
	fake.classic_sdp_len = 0;
	ev(ENGINE_SDP, n);
	run();
	ATF_CHECK_STREQ("second", got_sdp(a.id));
	/* A device the daemon does not know: nothing */
	fake.classic_sdp_len = 5;
	ev(ENGINE_SDP, 999);
	run();
	ATF_CHECK_STREQ("", got_sdp(b.id));
	/* Forgotten: the file goes */
	ATF_CHECK_EQ(0, daemon_forget(D, 30, a.id));
	run();
	ATF_CHECK_STREQ("", got_sdp(a.id));
	stop();
}

/* ENGINE_DONE for an engine request, as the engine would send it. */
static void
done_for(uint32_t req, int error)
{
	struct engine_event *e = mk(ENGINE_DONE, 0);

	e->req = req;
	e->error = error;
	fake_event(e);
}

/*
 * Task G7b part 4b: a Classic HID device connected gets its input device
 * from the engine's record, a descriptor past 512 octets included, with
 * USB's vendor numbers; its reports both ways through the Classic
 * engine; SET and GET passed on and answered; ENOTCONN once its link is
 * down.  An LE device's SET and GET stay EOPNOTSUPP (hid_kernel).
 */
ATF_TC_WITHOUT_HEAD(classic_hid);
ATF_TC_BODY(classic_hid, tc)
{
	static uint8_t map[600];
	struct device_store_device a;
	struct engine_event *e;
	struct sdp_hid h;
	uint8_t buf[64];
	size_t i;

	for (i = 0; i + 2 <= sizeof(map); i += 2) {
		map[i] = 0x05;			/* Usage Page (Generic Desktop) */
		map[i + 1] = 0x01;
	}
	memset(&h, 0, sizeof(h));
	h.control_psm = 0x0011;
	h.interrupt_psm = 0x0013;
	h.virtual_cable = h.reconnect_initiate = h.battery_power = -1;
	h.normally_connectable = h.boot_device = -1;
	h.descriptor = map;
	h.descriptor_len = sizeof(map);
	mkrec(&a, 0xd1, true, false, "DualSense");
	a.transport = DEVICE_STORE_CLASSIC;
	a.addr_type = DEVICE_STORE_ADDR_PUBLIC;
	a.addr[5] = 0x00;
	memset(&a.ltk, 0, sizeof(a.ltk));	/* a link key in its place */
	a.link.have = 1;
	memset(a.link.key, 0x5a, sizeof(a.link.key));
	preload(&a);
	start();
	fake.classic_sdp_len = sdp_hid_save(&h, fake.classic_sdp,
	    sizeof(fake.classic_sdp));
	ATF_REQUIRE(fake.classic_sdp_len > 0);
	fake.classic_pnp = (struct engine_pnp){ true, 2, 0x054c, 0x0ce6,
	    0x0100 };
	ev(ENGINE_CONNECTED, 1);		/* the only device: 1 */
	run();
	ATF_REQUIRE_EQ(1, ncreate);
	ATF_REQUIRE_EQ(sizeof(map), FB[0].desc_len);
	ATF_CHECK(memcmp(FB[0].desc, map, sizeof(map)) == 0);
	ATF_CHECK(FB[0].has_vendor);
	ATF_CHECK_EQ(0x054c, FB[0].vendor);
	ATF_CHECK_EQ(0x0ce6, FB[0].product);
	ATF_CHECK_EQ(1, daemon_inputs(D, a.id));
	fb_record(&FB[0], BTHID_OP_READY, 0, 0, NULL, 0);
	run();
	/* Input */
	e = mk(ENGINE_HID_REPORT, 1);
	e->report.index = 0;
	e->report.len = 3;
	memcpy(e->report.data, "\x01\x80\x7f", 3);
	fake_event(e);
	run();
	ATF_REQUIRE_EQ(3, fb_report(&FB[0], buf, sizeof(buf)));
	ATF_CHECK(memcmp(buf, "\x01\x80\x7f", 3) == 0);
	/* Output, to the Classic engine, not LE */
	fb_record(&FB[0], BTHID_OP_OUTPUT, 0, 0, "\x02\x01", 2);
	run();
	ATF_REQUIRE_EQ(1, fake.nclassic_send);
	ATF_CHECK_EQ(1, fake.classic_send_dev);
	ATF_REQUIRE_EQ(2, fake.classic_send_len);
	ATF_CHECK(memcmp(fake.classic_send, "\x02\x01", 2) == 0);
	ATF_CHECK_EQ(0, fake.nsend);
	done_for(fake.classic_send_req, 0);
	run();
	/* GET: answered with its data */
	fb_ask(&FB[0], BTHID_OP_GET, 6, 3, 5, NULL, 0);
	run();
	ATF_REQUIRE_EQ(1, fake.nclassic_ask);
	ATF_CHECK(fake.classic_ask_get);
	ATF_CHECK_EQ(1, fake.classic_ask_dev);
	ATF_CHECK_EQ(3, fake.classic_ask_type);
	ATF_CHECK_EQ(5, fake.classic_ask_id);
	ATF_CHECK_EQ(0, FB[0].nanswer);
	e = mk(ENGINE_HID_ANSWER, 1);
	e->req = fake.classic_ask_req;
	e->report.len = 3;
	memcpy(e->report.data, "\x05\x01\x02", 3);
	fake_event(e);
	done_for(fake.classic_ask_req, 0);
	run();
	ATF_REQUIRE_EQ(1, FB[0].nanswer);
	ATF_CHECK_EQ(6, FB[0].ans[0].sequence);
	ATF_CHECK_EQ(0, FB[0].ans[0].error);
	ATF_REQUIRE_EQ(3, FB[0].ans[0].length);
	ATF_CHECK(memcmp(FB[0].ans_data[0], "\x05\x01\x02", 3) == 0);
	/* SET: the engine's error answered */
	fb_ask(&FB[0], BTHID_OP_SET, 7, 2, 0, "\x03\x09", 2);
	run();
	ATF_REQUIRE_EQ(2, fake.nclassic_ask);
	ATF_CHECK(!fake.classic_ask_get);
	ATF_CHECK_EQ(2, fake.classic_ask_type);
	ATF_REQUIRE_EQ(2, fake.classic_ask_len);
	ATF_CHECK(memcmp(fake.classic_ask_data, "\x03\x09", 2) == 0);
	done_for(fake.classic_ask_req, EOPNOTSUPP);
	run();
	ATF_REQUIRE_EQ(2, FB[0].nanswer);
	ATF_CHECK_EQ(7, FB[0].ans[1].sequence);
	ATF_CHECK_EQ(EOPNOTSUPP, (int)FB[0].ans[1].error);
	ATF_CHECK_EQ(0, FB[0].ans[1].length);
	/* SET done: 0; GET done without data: EIO */
	fb_ask(&FB[0], BTHID_OP_SET, 8, 2, 0, "\x03", 1);
	run();
	done_for(fake.classic_ask_req, 0);
	fb_ask(&FB[0], BTHID_OP_GET, 9, 1, 0, NULL, 0);
	run();
	done_for(fake.classic_ask_req, 0);
	run();
	ATF_REQUIRE_EQ(4, FB[0].nanswer);
	ATF_CHECK(FB[0].ans[2].sequence == 8 && FB[0].ans[2].error == 0);
	ATF_CHECK(FB[0].ans[3].sequence == 9 &&
	    FB[0].ans[3].error == EIO);
	/* Refused by the engine at once: answered at once */
	fake.classic_ask_error = EINVAL;
	fb_ask(&FB[0], BTHID_OP_GET, 10, 0, 0, NULL, 0);
	run();
	ATF_REQUIRE_EQ(5, FB[0].nanswer);
	ATF_CHECK(FB[0].ans[4].sequence == 10 &&
	    FB[0].ans[4].error == EINVAL);
	fake.classic_ask_error = 0;
	/* The link down: the kernel told; questions ENOTCONN at once */
	ev(ENGINE_DISCONNECTED, 1);
	run();
	ATF_REQUIRE(FB[0].nlink > 0);
	ATF_CHECK_EQ(0, FB[0].link[FB[0].nlink - 1]);
	fb_ask(&FB[0], BTHID_OP_GET, 11, 1, 0, NULL, 0);
	run();
	ATF_REQUIRE_EQ(6, FB[0].nanswer);
	ATF_CHECK(FB[0].ans[5].sequence == 11 &&
	    FB[0].ans[5].error == ENOTCONN);
	ATF_CHECK_EQ(5, fake.nclassic_ask);
	stop();
}

/*
 * Task F4b (D147): the caches of paired devices given to each new engine;
 * saved and deleted as the engine says; deleted by forget and by pairing
 * again; others, and damaged files, not given.
 */
ATF_TC_WITHOUT_HEAD(gatt_cache);
ATF_TC_BODY(gatt_cache, tc)
{
	struct device_store_device a, b, c;
	uint8_t id[DAEMON_ID_SIZE];
	uint32_t n;

	mkrec(&a, 0xa1, true, true, "Mouse");
	mkrec(&b, 0xb1, false, false, "Unpaired");
	mkrec(&c, 0xc1, true, true, "Damaged");
	preload(&a);
	preload(&b);
	preload(&c);
	put_cache(a.id, "first", 0600);
	put_cache(b.id, "other", 0600);
	put_cache(c.id, "", 0600);
	start();
	n = num_of(0xa1);
	ATF_CHECK_EQ(1, fake.ncache_set);
	ATF_CHECK_STREQ("first", fake_cache(n));
	ATF_CHECK_STREQ("", fake_cache(num_of(0xc1)));
	ATF_CHECK_STREQ("", got_cache(c.id));	/* deleted */
	ATF_CHECK_STREQ("other", got_cache(b.id));	/* left */
	/* Made anew by the engine: saved */
	(void)le_cache_set(NULL, n, (const uint8_t *)"second", 6);
	ev(ENGINE_CACHE, n);
	run();
	ATF_CHECK_STREQ("second", got_cache(a.id));
	/* Dropped by the engine: deleted */
	(void)le_cache_set(NULL, n, NULL, 0);
	ev(ENGINE_CACHE, n);
	run();
	ATF_CHECK_STREQ("", got_cache(a.id));
	/* Forgotten: the file and the engine's copy */
	(void)le_cache_set(NULL, n, (const uint8_t *)"third", 5);
	ev(ENGINE_CACHE, n);
	run();
	ATF_CHECK_STREQ("third", got_cache(a.id));
	ATF_CHECK_EQ(0, daemon_forget(D, 30, a.id));
	run();
	ATF_CHECK_STREQ("", got_cache(a.id));
	ATF_CHECK_STREQ("", fake_cache(n));
	iE = nE;		/* the device removed: seen elsewhere */
	/* Paired again: a cache under the same ID goes */
	find_app(0x61, true, 0x03c2, id);
	put_cache(id, "stale", 0600);
	ATF_CHECK_STREQ("stale", got_cache(id));
	ATF_CHECK_EQ(DAEMON_W_NONE, pair_one(31, id, false));
	ATF_CHECK_STREQ("", got_cache(id));
	stop();
	/* Open to others: not used, left alone */
	put_cache(c.id, "open", 0644);
	start();
	ATF_CHECK_STREQ("", fake_cache(num_of(0xc1)));
	ATF_CHECK_STREQ("open", got_cache(c.id));
	stop();
}

/* Task F5b: a saved IRK reaches the engine with the device; none, none. */
ATF_TC_WITHOUT_HEAD(irk_passed);
ATF_TC_BODY(irk_passed, tc)
{
	struct device_store_device a, b;
	size_t i;

	mkrec(&a, 0xa1, true, true, "Keyboard");
	a.irk.have = 1;
	memset(a.irk.key, 0x3c, sizeof(a.irk.key));
	mkrec(&b, 0xb1, true, true, "Mouse");
	preload(&a);
	preload(&b);
	start();
	ATF_REQUIRE_EQ(2, fake.nlist);
	for (i = 0; i < fake.nlist; i++) {
		if (fake.list[i].addr[0] == 0xa1)
			ATF_CHECK(fake.list[i].has_irk && memcmp(
			    fake.list[i].irk, a.irk.key, 16) == 0);
		else
			ATF_CHECK(!fake.list[i].has_irk);
	}
	stop();
}

ATF_TC_WITHOUT_HEAD(pair_kind);
ATF_TC_BODY(pair_kind, tc)
{
	struct device_store_device r;
	uint8_t id[DAEMON_ID_SIZE];

	start();
	find_app(0x61, true, 0x03c1, id);	/* Keyboard */
	ATF_CHECK_EQ(DAEMON_W_KEYBOARD_WITHOUT_CODE, pair_one(20, id, false));
	read_rec(id, &r);
	ATF_CHECK_STREQ("keyboard", r.kind);
	find_app(0x62, true, 0x03c1, id);
	ATF_CHECK_EQ(DAEMON_W_NONE, pair_one(21, id, true));
	read_rec(id, &r);
	ATF_CHECK_STREQ("keyboard", r.kind);
	find_app(0x63, true, 0x03c2, id);	/* Mouse */
	ATF_CHECK_EQ(DAEMON_W_NONE, pair_one(22, id, false));
	read_rec(id, &r);
	ATF_CHECK_STREQ("mouse", r.kind);
	find_app(0x64, false, 0, id);		/* nothing advertised */
	ATF_CHECK_EQ(DAEMON_W_NONE, pair_one(23, id, false));
	read_rec(id, &r);
	ATF_CHECK_STREQ("", r.kind);
	find_app(0x65, true, 0x0080, id);	/* Generic Computer: not HID */
	ATF_CHECK_EQ(DAEMON_W_NONE, pair_one(24, id, false));
	read_rec(id, &r);
	ATF_CHECK_STREQ("", r.kind);
	stop();
}

ATF_TC_WITHOUT_HEAD(hid_release_refused);
ATF_TC_BODY(hid_release_refused, tc)
{
	struct device_store_device a;
	uint8_t buf[ENGINE_HID_MAX], r[33];
	uint32_t n;

	mkrec(&a, 0xa1, true, true, "Keyboard");
	preload(&a);
	start();
	n = ready_with(0xa1, MAP_256, sizeof(MAP_256));
	ATF_REQUIRE_EQ(1, ncreate);
	fb_record(&FB[0], BTHID_OP_READY, 0, 0, NULL, 0);
	run();
	memset(r, 0xff, sizeof(r));
	ev_report(n, 0, r, sizeof(r));
	run();
	ATF_CHECK_EQ((ssize_t)sizeof(r), fb_report(&FB[0], buf, sizeof(buf)));
	ev(ENGINE_DISCONNECTED, n);
	run();
	(void)next(DAEMON_DEVICE);
	ATF_CHECK_EQ(1, FB[0].nlink);
	ATF_CHECK_EQ(-1, fb_report(&FB[0], buf, sizeof(buf)));
	ATF_CHECK_EQ(1, daemon_inputs(D, a.id));
	no_more();
	stop();
}

/*
 * No graph yet, as at boot before devd has run (task E4b): bluetoothd
 * starts, waits, and attaches once the graph is there.
 */
ATF_TC_WITHOUT_HEAD(adapter_waits);
ATF_TC_BODY(adapter_waits, tc)
{
	const struct daemon_event *e;
	struct device_store_device a;
	struct daemon_device list[8];
	uint8_t id[DAEMON_ID_SIZE];

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	nE = iE = 0;
	now_ = 100;
	clock_s_fn = fclock;
	hid_open = fb_open;
	hid_ioctl = fb_ioctl;
	fake_reset();
	fake.new_error = ENXIO;
	ATF_REQUIRE((storefd = open(".", O_RDONLY | O_DIRECTORY)) >= 0);
	ATF_REQUIRE((D = daemon_new("ubt0", storefd, NULL, collect, NULL)) !=
	    NULL);
	close(storefd);			/* the daemon has its own */
	ATF_CHECK(!fake.live);
	ATF_CHECK_EQ(0, (int)daemon_devices(D, list, 8));
	ATF_CHECK_EQ(ENXIO, daemon_scan(D, 1, true));
	memset(id, 0xa1, sizeof(id));
	ATF_CHECK_EQ(0, daemon_pair(D, 2, id, true, false));
	run();
	check_reply(2, ENXIO);
	/* Still not there: tried again, nothing else. */
	daemon_check(D);
	ATF_CHECK_EQ(2, fake.nnew);
	ATF_CHECK(!fake.live);
	/* There: attached, the store read, the list set once started. */
	fake.new_error = 0;
	daemon_check(D);
	ATF_CHECK_EQ(3, fake.nnew);
	ATF_REQUIRE(fake.live);
	ATF_CHECK_EQ(1, (int)daemon_devices(D, list, 8));
	ev_done(fake.start_req, 0);
	run();
	ATF_REQUIRE_EQ(1, fake.nreconnect);
	ATF_CHECK_EQ(0xa1, fake.list[0].addr[0]);
	/* Clients are told it is there (task E6b). */
	if ((e = next(DAEMON_ADAPTER)) != NULL) {
		ATF_CHECK(!e->removed);
		ATF_CHECK(e->adapter.on);
		ATF_CHECK_STREQ("ubt0", e->adapter.unit);
		ATF_CHECK_STREQ("host (ubt0)", e->adapter.name);
		ATF_CHECK_EQ(0xcc, e->adapter.addr[0]);
	}
	/* The same graph: nothing done. */
	daemon_check(D);
	ATF_CHECK_EQ(3, fake.nnew);
	ATF_CHECK_EQ(0, fake.nfree);
	no_more();
	daemon_free(D);
	D = NULL;
}

/* How many descriptors are open, to show nothing leaks. */
static int
open_fds(void)
{
	int fd, n;

	for (fd = n = 0; fd < 1024; fd++)
		if (fcntl(fd, F_GETFD) != -1)
			n++;
	return (n);
}

/*
 * The adapter goes, as across a suspend (K176), and comes back: links let
 * go, requests failed, the input device kept, everything set up again.
 */
ATF_TC_WITHOUT_HEAD(adapter_gone);
ATF_TC_BODY(adapter_gone, tc)
{
	struct device_store_device a;
	struct daemon_device list[8];
	const struct daemon_event *e;
	int fds, i;

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	start();
	(void)mouse_ready(0xa1);
	fb_record(&FB[0], BTHID_OP_READY, 0, 0, NULL, 0);
	run();
	fds = open_fds();
	ATF_CHECK_EQ(0, daemon_scan(D, 5, true));
	/* Gone. */
	fake.id_error = ENXIO;
	fake.new_error = ENXIO;
	daemon_check(D);
	ATF_CHECK_EQ(1, fake.nfree);
	ATF_CHECK(!fake.live);
	run();
	check_reply(5, ENXIO);
	if ((e = next(DAEMON_DEVICE)) != NULL)
		ATF_CHECK(!e->device.connected);
	ATF_REQUIRE_EQ(1, FB[0].nlink);
	ATF_CHECK_EQ(0, FB[0].link[0]);
	ATF_CHECK_EQ(1, daemon_inputs(D, a.id));	/* kept */
	ATF_CHECK_EQ(1, (int)daemon_devices(D, list, 8));
	ATF_CHECK_EQ(ENXIO, daemon_scan(D, 6, true));
	/* Still gone: no second free. */
	daemon_check(D);
	ATF_CHECK_EQ(1, fake.nfree);
	/* Back. */
	fake.id_error = fake.new_error = 0;
	fake.node_id = fake.now_id = 0x11;
	daemon_check(D);
	ATF_REQUIRE(fake.live);
	ev_done(fake.start_req, 0);
	run();
	ATF_CHECK_EQ(2, fake.nreconnect);
	(void)mouse_ready(0xa1);
	ATF_CHECK_EQ(1, ncreate);		/* the same input device */
	ATF_REQUIRE_EQ(2, FB[0].nlink);
	ATF_CHECK_EQ(1, FB[0].link[1]);
	ATF_CHECK_EQ(fds, open_fds());
	/* Many times over, gone and rebuilt: still nothing left behind. */
	for (i = 0; i < 50; i++) {
		fake.node_id = fake.now_id = (uint32_t)(0x100 + i);
		daemon_check(D);
		ev_done(fake.start_req, 0);
		run();
	}
	ATF_CHECK_EQ(54, fake.nnew);	/* 1 + 2 while gone + 1 + 50 */
	ATF_CHECK_EQ(fds, open_fds());
	iE = nE;
	stop();
}

/*
 * The graph built again between two checks (K176's nine seconds): the
 * name is the same, the ID is not (D108).  Let go and attached again at
 * once; a different adapter in its place brings its own devices.
 */
ATF_TC_WITHOUT_HEAD(adapter_rebuilt);
ATF_TC_BODY(adapter_rebuilt, tc)
{
	struct device_store_device a;
	struct daemon_device list[8];
	uint8_t addr[ENGINE_ADDR_SIZE];

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	start();
	(void)mouse_ready(0xa1);
	fake.now_id = 0x11;
	fake.node_id = 0x11;
	daemon_check(D);
	ATF_CHECK_EQ(1, fake.nfree);
	ATF_CHECK_EQ(2, fake.nnew);
	ATF_REQUIRE(fake.live);
	run();
	(void)next(DAEMON_DEVICE);		/* let go */
	ev_done(fake.start_req, 0);
	run();
	ATF_CHECK_EQ(2, fake.nreconnect);
	ATF_CHECK_EQ(1, (int)fake.nlist);
	/*
	 * Rebuilt, but no address yet (K191): not taken for another
	 * adapter; the devices stay, and it is attached once there is one.
	 */
	memset(fake.addr, 0, sizeof(fake.addr));
	fake.now_id = fake.node_id = 0x13;
	daemon_check(D);
	ATF_CHECK(!fake.live);
	ATF_CHECK_EQ(1, (int)daemon_devices(D, list, 8));
	ATF_CHECK_EQ(-1, faccessat(storefd, "000000000000", F_OK, 0));
	run();
	iE = nE;
	fake.addr[0] = 0xcc;	/* back to fake_le.c's adapter */
	fake.addr[1] = 0xbb;
	fake.addr[2] = 0xaa;
	fake.addr[3] = 0x22;
	fake.addr[4] = 0x11;
	daemon_check(D);
	ATF_REQUIRE(fake.live);
	ATF_CHECK_EQ(1, (int)daemon_devices(D, list, 8));
	ev_done(fake.start_req, 0);
	run();
	ATF_CHECK_EQ(1, (int)fake.nlist);
	/* The service could not tell: nothing let go, asked again later. */
	fake.id_error = EIO;
	daemon_check(D);
	ATF_CHECK_EQ(3, fake.nfree);	/* rebuilt, 0x13, the zero-address try */
	fake.id_error = 0;
	/* Another adapter as ubt0: none of the first one's devices. */
	fake.addr[0] = 0xdd;
	fake.now_id = fake.node_id = 0x12;
	daemon_check(D);
	ATF_REQUIRE(fake.live);
	ATF_CHECK_EQ(0, (int)daemon_devices(D, list, 8));
	ATF_CHECK_EQ(-1, daemon_inputs(D, a.id));	/* no such device */
	ATF_CHECK(send(FB[0].peer, "x", 1, 0) < 0);	/* its input closed */
	daemon_addr(D, addr);
	ATF_CHECK_EQ(0xdd, addr[0]);
	ATF_CHECK_EQ(0, faccessat(storefd, "001122aabbdd", F_OK, 0));
	ev_done(fake.start_req, 0);
	run();
	ATF_CHECK_EQ(0, (int)fake.nlist);
	iE = nE;
	stop();
}

/*
 * Reset by another program, as with "hccontrol reset" (G11): the same
 * graph, no longer set up.  Let go once, with the devices' input devices
 * kept, and attached again when rc.d/bluetooth builds the graph again.
 */
ATF_TC_WITHOUT_HEAD(adapter_reset);
ATF_TC_BODY(adapter_reset, tc)
{
	struct device_store_device a;
	struct daemon_device list[8];
	const struct daemon_event *e;
	int fds;

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	start();
	(void)mouse_ready(0xa1);
	fb_record(&FB[0], BTHID_OP_READY, 0, 0, NULL, 0);
	run();
	fds = open_fds();
	/* Set up: nothing happens. */
	daemon_check(D);
	ATF_CHECK_EQ(1, fake.nready);
	ATF_CHECK_EQ(0, fake.nfree);
	/* The kernel could not say: nothing let go. */
	fake.ready_error = EIO;
	daemon_check(D);
	ATF_CHECK_EQ(0, fake.nfree);
	fake.ready_error = 0;
	/* Reset: let go, and not attached again while not set up. */
	fake.reset = true;
	fake.new_error = ENXIO;
	daemon_check(D);
	ATF_CHECK_EQ(1, fake.nfree);
	ATF_CHECK(!fake.live);
	run();
	if ((e = next(DAEMON_DEVICE)) != NULL)
		ATF_CHECK(!e->device.connected);
	ATF_CHECK_EQ(1, daemon_inputs(D, a.id));	/* kept */
	ATF_CHECK_EQ(1, (int)daemon_devices(D, list, 8));
	daemon_check(D);
	ATF_CHECK_EQ(1, fake.nfree);
	ATF_CHECK(!fake.live);
	/* rc.d/bluetooth builds it again: back, the same input device. */
	fake.reset = false;
	fake.new_error = 0;
	fake.node_id = fake.now_id = 0x11;
	daemon_check(D);
	ATF_REQUIRE(fake.live);
	ev_done(fake.start_req, 0);
	run();
	(void)mouse_ready(0xa1);
	ATF_CHECK_EQ(1, ncreate);
	ATF_CHECK_EQ(fds, open_fds());
	iE = nE;
	stop();
}

/* Records read back from the adapter's folder, for the import (G12). */
static struct device_store_device got[8];
static int ngot;

static void
got_one(void *arg __unused, const struct device_store_device *r)
{
	if (ngot < (int)nitems(got))
		got[ngot++] = *r;
}

static void
got_log(void *arg __unused, const char *file __unused,
    const char *what __unused)
{
}

static const struct device_store_device *
got_named(const char *name)
{
	int i;

	for (i = 0; i < ngot; i++)
		if (got[i].name_len == strlen(name) &&
		    memcmp(got[i].name, name, got[i].name_len) == 0)
			return (&got[i]);
	return (NULL);
}

/*
 * hcsecd's pairings imported once (task G12): a key from the
 * configuration and one from the key file make devices, unauthenticated;
 * a device already known, one with only a PIN and one with neither are
 * skipped; nothing the second time, even after a forget.
 */
ATF_TC_WITHOUT_HEAD(import_hcsecd);
ATF_TC_BODY(import_hcsecd, tc)
{
	struct device_store_device a;
	struct daemon_device list[8];
	const struct device_store_device *r;
	int i;

	memset(&a, 0, sizeof(a));
	memset(a.id, 0xa1, sizeof(a.id));
	a.addr_type = DEVICE_STORE_ADDR_PUBLIC;
	a.transport = DEVICE_STORE_CLASSIC;
	a.addr[0] = 0x01;			/* 00:00:00:00:00:01 */
	a.name_len = 5;
	memcpy(a.name, "Known", 5);
	a.link.have = 1;
	preload(&a);
	h_conf =
	    "# hcsecd.conf\n"
	    "device {\n\tbdaddr 00:00:00:00:00:01;\n\tname \"Again\";\n"
	    "\tkey 0x000102030405060708090a0b0c0d0e0f;\n\tpin nopin;\n}\n"
	    "device {\n\tbdaddr 00:00:00:00:00:02;\n\tname \"Conf key\";\n"
	    "\tkey 0x101112131415161718191a1b1c1d1e1f;\n\tpin nopin;\n}\n"
	    "device { bdaddr 00:00:00:00:00:03; name \"File key\"; "
	    "key nokey; pin nopin; }\n"
	    "device { bdaddr 00:00:00:00:00:04; name \"PIN only\"; "
	    "key nokey; pin \"0000\"; }\n"
	    "device { bdaddr 00:00:00:00:00:05; name \"Neither\"; "
	    "key nokey; pin nopin; }\n"
	    "device {\n\tbdaddr\t00:11:22:33:44:55;\n\tname\t\"Dummy\";\n"
	    "\tkey\t0x00112233445566778899aabbccddeeff;\n\tpin\tnopin;\n}\n";
	h_keys =
	    "00:00:00:00:00:03 202122232425262728292a2b2c2d2e2f\n"
	    "00:00:00:00:00:09 303132333435363738393a3b3c3d3e3f\n"
	    "not a line\n";
	h_calls = 0;
	start();
	ATF_CHECK_EQ(1, h_calls);
	ATF_CHECK_EQ(3, (int)daemon_devices(D, list, 8));
	ATF_CHECK_EQ(0, faccessat(dirfd_, "imported-hcsecd", F_OK, 0));
	ngot = 0;
	ATF_REQUIRE_EQ(3, device_store_load(dirfd_, geteuid(), got_one,
	    got_log, NULL));
	ATF_CHECK(got_named("Known") != NULL);	/* not replaced */
	ATF_CHECK(got_named("Again") == NULL);
	ATF_REQUIRE((r = got_named("Conf key")) != NULL);
	ATF_CHECK(r->addr[0] == 0x02 && r->addr_type ==
	    DEVICE_STORE_ADDR_PUBLIC && r->transport == DEVICE_STORE_CLASSIC);
	ATF_CHECK(r->link.have && !r->link.authenticated && !r->link.sc);
	for (i = 0; i < 16; i++)
		ATF_CHECK_EQ(0x10 + i, r->link.key[i]);
	ATF_REQUIRE((r = got_named("File key")) != NULL);
	ATF_CHECK(r->addr[0] == 0x03 && r->link.have);
	for (i = 0; i < 16; i++)
		ATF_CHECK_EQ(0x20 + i, r->link.key[i]);
	ATF_CHECK(got_named("PIN only") == NULL);
	ATF_CHECK(got_named("Neither") == NULL);
	ATF_CHECK(got_named("Dummy") == NULL);	/* FreeBSD's example */
	/* Forgotten, then started again: not brought back. */
	ATF_REQUIRE((r = got_named("Conf key")) != NULL);
	ATF_CHECK_EQ(0, daemon_forget(D, 9, r->id));
	run();
	iE = nE;
	stop();
	start();
	ATF_CHECK_EQ(1, h_calls);		/* the mark: not asked again */
	ATF_CHECK_EQ(2, (int)daemon_devices(D, list, 8));
	iE = nE;
	stop();
	h_conf = h_keys = NULL;
}

/* Files not read, or not understood: nothing made; a read is retried. */
ATF_TC_WITHOUT_HEAD(import_hcsecd_fails);
ATF_TC_BODY(import_hcsecd_fails, tc)
{
	struct daemon_device list[8];

	h_calls = 0;
	h_error = EIO;
	start();
	ATF_CHECK_EQ(1, h_calls);
	ATF_CHECK_EQ(-1, faccessat(dirfd_, "imported-hcsecd", F_OK, 0));
	iE = nE;
	stop();
	h_error = 0;
	h_conf = "device { bdaddr 00:00:00:00:00:02; key 0x1011; } junk\n";
	start();
	ATF_CHECK_EQ(2, h_calls);			/* tried again */
	ATF_CHECK_EQ(0, (int)daemon_devices(D, list, 8));
	ATF_CHECK_EQ(0, faccessat(dirfd_, "imported-hcsecd", F_OK, 0));
	iE = nE;
	stop();
	h_conf = NULL;
}

/* The kernel's requests and failures. */
ATF_TC_WITHOUT_HEAD(hid_kernel);
ATF_TC_BODY(hid_kernel, tc)
{
	struct device_store_device a;

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	start();
	(void)mouse_ready(0xa1);
	fb_record(&FB[0], BTHID_OP_READY, 0, 0, NULL, 0);
	fb_record(&FB[0], BTHID_OP_SET, 5, 0, "\x03\x01", 2);
	fb_record(&FB[0], BTHID_OP_GET, 6, 8, NULL, 0);
	fb_record(&FB[0], 9, 7, 0, NULL, 0);	/* not known */
	fb_record(&FB[0], 9, 0, 0, NULL, 0);	/* no answer wanted */
	run();
	ATF_REQUIRE_EQ(3, FB[0].nanswer);
	ATF_CHECK_EQ(5, FB[0].ans[0].sequence);
	ATF_CHECK_EQ(EOPNOTSUPP, (int)FB[0].ans[0].error);
	ATF_CHECK_EQ(6, FB[0].ans[1].sequence);
	ATF_CHECK_EQ(7, FB[0].ans[2].sequence);
	ATF_CHECK_EQ(0, FB[0].ans[0].length);
	ATF_CHECK_EQ(0, fake.nsend);
	ATF_CHECK_EQ(1, daemon_inputs(D, a.id));
	/* A record whose length is wrong is ignored. */
	ATF_REQUIRE_EQ(5, send(FB[0].peer, "\x02\x00\x00\x00\x00", 5, 0));
	{
		uint8_t r[sizeof(struct bthid_record) + 2];
		struct bthid_record h;

		memset(&h, 0, sizeof(h));
		h.operation = BTHID_OP_OUTPUT;
		h.length = 4;		/* but 2 follow */
		memcpy(r, &h, sizeof(h));
		r[sizeof(h)] = 2;
		r[sizeof(h) + 1] = 1;
		ATF_REQUIRE_EQ((ssize_t)sizeof(r), send(FB[0].peer, r,
		    sizeof(r), 0));
	}
	run();
	ATF_CHECK_EQ(0, fake.nsend);
	ATF_CHECK_EQ(1, daemon_inputs(D, a.id));
	/* Attaching failed: the instance is closed. */
	ev(ENGINE_DISCONNECTED, num_of(0xa1));
	run();
	(void)mouse_ready(0xa1);
	ATF_CHECK_EQ(1, ncreate);
	fb_record(&FB[0], BTHID_OP_READY, 0, ENXIO, NULL, 0);
	run();
	ATF_CHECK_EQ(0, daemon_inputs(D, a.id));
	/* The kernel side goes away: closed too. */
	ev(ENGINE_DISCONNECTED, num_of(0xa1));
	(void)mouse_ready(0xa1);
	ATF_CHECK_EQ(2, ncreate);
	ATF_CHECK_EQ(1, daemon_inputs(D, a.id));
	/* A datagram pair gives no EOF on close: as the device would. */
	ATF_REQUIRE_EQ(0, shutdown(FB[1].fd, SHUT_RD));
	run();
	ATF_CHECK_EQ(0, daemon_inputs(D, a.id));
	iE = nE;
	stop();
}

/* Two services, two input devices; vendor numbers only from USB. */
ATF_TC_WITHOUT_HEAD(hid_services);
ATF_TC_BODY(hid_services, tc)
{
	struct device_store_device a;
	char want[HID_DEVICE_ID_SIZE];
	uint8_t buf[16];
	uint32_t n;

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	start();
	n = num_of(0xa1);
	ev(ENGINE_CONNECTED, n);
	ev(ENGINE_SECURED, n);
	ev_service(n, 0, MAP, sizeof(MAP), 1);
	ev_service(n, 2, MAP2, sizeof(MAP2), 1);
	ev(ENGINE_HID_READY, n);
	ev_report(n, 2, "\x07", 1);
	run();
	ATF_REQUIRE_EQ(2, ncreate);
	id_text(0xa1, 0, want, sizeof(want));
	ATF_CHECK_STREQ(want, FB[0].id);
	id_text(0xa1, 2, want, sizeof(want));
	ATF_CHECK_STREQ(want, FB[1].id);
	ATF_CHECK(!FB[0].has_vendor);
	ATF_CHECK(!FB[1].has_vendor);
	ATF_CHECK_EQ(-1, fb_report(&FB[0], buf, sizeof(buf)));
	ATF_CHECK_EQ(1, fb_report(&FB[1], buf, sizeof(buf)));
	fb_record(&FB[1], BTHID_OP_OUTPUT, 0, 0, "\x09", 1);
	run();
	ATF_REQUIRE_EQ(1, fake.nsend);
	ATF_CHECK_EQ(2, fake.send[0].index);
	ATF_CHECK_EQ(2, daemon_inputs(D, a.id));
	iE = nE;
	stop();
}

/* The kernel refuses: no input device, and the daemon goes on. */
ATF_TC_WITHOUT_HEAD(hid_refused);
ATF_TC_BODY(hid_refused, tc)
{
	struct device_store_device a;
	uint32_t n;

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	start();
	info_version = BTHID_VERSION + 1;
	n = mouse_ready(0xa1);
	ATF_CHECK_EQ(0, ncreate);
	ATF_CHECK_EQ(0, daemon_inputs(D, a.id));
	info_version = BTHID_VERSION;
	create_error = EEXIST;
	ev(ENGINE_DISCONNECTED, n);
	(void)mouse_ready(0xa1);
	ATF_CHECK_EQ(0, daemon_inputs(D, a.id));
	create_error = 0;
	/* Not secured, or HID failed: no input device. */
	ev(ENGINE_DISCONNECTED, n);
	ev(ENGINE_CONNECTED, n);
	ev_service(n, 0, MAP, sizeof(MAP), 2);
	ev(ENGINE_HID_READY, n);
	ev(ENGINE_SECURED, n);
	ev_service(n, 0, MAP, sizeof(MAP), 2);
	{
		struct engine_event *e = mk(ENGINE_HID_READY, n);

		e->error = ETIMEDOUT;
		fake_event(e);
	}
	run();
	ATF_CHECK_EQ(0, ncreate);
	ATF_CHECK_EQ(0, daemon_inputs(D, a.id));
	iE = nE;
	stop();
}

/* Names for /dev/bthid: printable ASCII (D131), cut, never empty. */
ATF_TC_WITHOUT_HEAD(hid_names);
ATF_TC_BODY(hid_names, tc)
{
	struct device_store_device a;
	uint8_t long_name[200];
	size_t i;

	/* 78 ASCII bytes, then a 2-byte character: one '?' fits. */
	memset(long_name, 'm', 78);
	long_name[78] = 0xc3;
	long_name[79] = 0xa9;
	for (i = 80; i < sizeof(long_name); i++)
		long_name[i] = 'z';
	mkrec(&a, 0xa1, true, true, "x");
	memcpy(a.name, long_name, sizeof(long_name));
	a.name_len = sizeof(long_name);
	preload(&a);
	start();
	(void)mouse_ready(0xa1);
	ATF_REQUIRE_EQ(1, ncreate);
	ATF_CHECK_EQ(79, (int)strlen(FB[0].name));
	ATF_CHECK_EQ('?', FB[0].name[78]);
	stop();

	/* C0, ESC, DEL, C1 in UTF-8, bad UTF-8, an accent: each byte '?'. */
	mkrec(&a, 0xa1, true, true,
	    "A\x1b" "[31mB\x07\x7f\xc2\x9b\xff\xc3\xa9" "C");
	preload(&a);
	start();
	(void)mouse_ready(0xa1);
	ATF_CHECK_STREQ("A?[31mB???????C", FB[0].name);
	stop();

	mkrec(&a, 0xa1, true, true, "\x01\tbad");
	preload(&a);
	start();
	(void)mouse_ready(0xa1);
	ATF_CHECK_STREQ("??bad", FB[0].name);
	stop();

	mkrec(&a, 0xa1, true, true, "");
	preload(&a);
	start();
	(void)mouse_ready(0xa1);
	ATF_CHECK_STREQ("Bluetooth device", FB[0].name);
	stop();
}

/* Events in any order, for any device, never stop the daemon. */
ATF_TC_WITHOUT_HEAD(any_order);
ATF_TC_BODY(any_order, tc)
{
	struct device_store_device a;
	struct engine_event *e;
	uint8_t id[DAEMON_ID_SIZE];
	uint32_t nums[4];
	int i, k, h_index, r_index;
	uint16_t h_map_len, r_len;
	uint8_t f_type, f_addr0, f_name_len, k_id_type, k_id_addr5, h_source;
	bool k_present, k_has_id, h_has_pnp;

	memset(id, 0x99, sizeof(id));

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	start();
	discard = true;
	nums[0] = 0;
	nums[1] = num_of(0xa1);
	nums[2] = 9999;
	nums[3] = nums[1] + 1;
	srandom(1);
	for (i = 0; i < 20000; i++) {
		k = (int)(random() % 14);
		if (k == 12) {
			if (random() & 1)
				memcpy(id, a.id, sizeof(id));
			switch (random() % 4) {
			case 0:
				(void)daemon_pair(D, (uint32_t)i, id,
				    random() & 1, random() & 1);
				break;
			case 1:
				(void)daemon_scan(D, (uint32_t)i,
				    random() & 1);
				break;
			case 2:
				(void)daemon_cancel(D, (uint32_t)(i - 1));
				break;
			default:
				(void)daemon_forget(D, (uint32_t)i, id);
				if (random() % 50 == 0)
					preload(&a);
				break;
			}
			continue;
		}
		if (k == 13) {
			if (nFB > 0) {
				struct fb *f = &FB[random() % nFB];
				uint8_t r[24];
				size_t j;

				for (j = 0; j < sizeof(r); j++)
					r[j] = (uint8_t)random();
				(void)send(f->peer, r,
				    (size_t)(random() % sizeof(r)), 0);
			}
			run();
			continue;
		}
		e = mk((enum engine_event_kind)k, nums[random() % 4]);
		e->req = (uint32_t)(random() % 40);
		e->error = (random() & 1) ? 0 : EIO;
		/*
		 * Every value is drawn, in the same order, but only the
		 * kind's own part is filled: the parts share their bytes.
		 */
		f_type = (uint8_t)(random() % 2);
		f_addr0 = (uint8_t)(random() % 8);
		f_name_len = (uint8_t)random();
		k_present = random() & 1;
		k_has_id = random() & 1;
		k_id_type = (uint8_t)(random() % 3);
		k_id_addr5 = (uint8_t)random();
		h_index = (int)(random() % 1200) - 100;
		h_map_len = (uint16_t)(random() % 600);
		h_has_pnp = random() & 1;
		h_source = (uint8_t)(random() % 3);
		r_index = (int)(random() % 4);
		r_len = (uint16_t)(random() % 600);
		switch (e->kind) {
		case ENGINE_FOUND:
			e->found.addr_type = f_type;
			e->found.addr[0] = f_addr0;
			e->found.addr[5] = 0xc0;
			e->found.name_len = f_name_len;
			break;
		case ENGINE_KEYS:
			e->keys.key.present = k_present;
			e->keys.has_id = k_has_id;
			e->keys.id_type = k_id_type;
			e->keys.id_addr[5] = k_id_addr5;
			break;
		case ENGINE_HID_SERVICE:
			e->hid.index = h_index;
			e->hid.map_len = h_map_len;
			e->hid.has_pnp = h_has_pnp;
			e->hid.vendor_source = h_source;
			break;
		case ENGINE_HID_REPORT:
			e->report.index = r_index;
			e->report.len = r_len;
			break;
		default:
			break;
		}
		fake_event(e);
		if (random() % 4 == 0) {
			now_ += random() % 3;
			run();
		}
	}
	run();
	stop();
}

/* local_name from FreeBSD's adapter configuration files. */
static int
conf(const char *text, char *name, size_t size)
{
	FILE *f;
	int r;

	ATF_REQUIRE((f = fmemopen(__DECONST(char *, text), strlen(text),
	    "r")) != NULL);
	r = daemon_conf_name(f, name, size);
	fclose(f);
	return (r);
}

ATF_TC_WITHOUT_HEAD(conf_name);
ATF_TC_BODY(conf_name, tc)
{
	char name[ENGINE_NAME_MAX + 1];

	strcpy(name, "old");
	ATF_CHECK_EQ(0, conf("# local_name=\"x\"\n"
	    "authentication_enable=\"NO\"\n", name, sizeof(name)));
	ATF_CHECK_STREQ("old", name);
	ATF_CHECK_EQ(1, conf("local_name=\"My laptop\"\n", name,
	    sizeof(name)));
	ATF_CHECK_STREQ("My laptop", name);
	ATF_CHECK_EQ(-1, conf("  local_name='It''s'\n", name, sizeof(name)));
	ATF_CHECK_EQ(1, conf("local_name='Single $quoted'  # c\n", name,
	    sizeof(name)));
	ATF_CHECK_STREQ("Single $quoted", name);
	ATF_CHECK_EQ(1, conf("local_name=word\n", name, sizeof(name)));
	ATF_CHECK_STREQ("word", name);
	ATF_CHECK_EQ(1, conf("local_name=\"a\"\nlocal_name=\"b\"\n", name,
	    sizeof(name)));
	ATF_CHECK_STREQ("b", name);
	/* What would need a shell is not used. */
	strcpy(name, "old");
	ATF_CHECK_EQ(-1, conf("local_name=\"`uname -n`\"\n", name,
	    sizeof(name)));
	ATF_CHECK_EQ(-1, conf("local_name=\"$host\"\n", name, sizeof(name)));
	ATF_CHECK_EQ(-1, conf("local_name=two words\n", name, sizeof(name)));
	ATF_CHECK_EQ(-1, conf("local_name=\"open\n", name, sizeof(name)));
	ATF_CHECK_EQ(-1, conf("local_name=\"\"\n", name, sizeof(name)));
	ATF_CHECK_EQ(-1, conf("local_name=\"a\"x\n", name, sizeof(name)));
	ATF_CHECK_EQ(-1, conf("local_name=\"ok\"\nlocal_name=$x\n", name,
	    sizeof(name)));
	ATF_CHECK_STREQ("old", name);
	ATF_CHECK_EQ(1, conf("local_name=$x\nlocal_name=\"ok\"\n", name,
	    sizeof(name)));
	ATF_CHECK_STREQ("ok", name);
	/* Too long for the caller. */
	ATF_CHECK_EQ(-1, conf("local_name=\"abcdef\"\n", name, 4));
}

/*
 * Task E6a: connect, with the saved key; the reply once the link is
 * secured; what the engine's errors become; cancel; and a key that was
 * refused, accepted again.
 */
/* A value from the engine: handle's, len octets of v. */
static void
ev_value(uint32_t dev, uint16_t handle, const char *v, size_t len)
{
	struct engine_event *e = mk(ENGINE_GATT_NOTIFY, dev);

	e->code = handle;
	e->report.len = (uint16_t)len;
	memcpy(e->report.data, v, len);
	fake_event(e);
}

/* How many events of kind are left to look at; all looked at. */
static int
left(enum daemon_event_kind kind, const uint8_t *id)
{
	int n = 0;

	for (; iE < nE; iE++)
		if (E[iE].kind == kind && (id == NULL ||
		    memcmp(E[iE].device.id, id, DAEMON_ID_SIZE) == 0))
			n++;
	return (n);
}

/*
 * Watches (task F6b2b, D201): each on checked by the engine, the last
 * off passed on, a failed on taken back, values, and every watch ending
 * with the link, with or without a record, and with the adapter.
 */
ATF_TC_WITHOUT_HEAD(gatt_watch);
ATF_TC_BODY(gatt_watch, tc)
{
	struct device_store_device a;
	const struct daemon_event *e;
	uint8_t id[DAEMON_ID_SIZE];
	uint32_t n, m, r1, r2;
	int i;

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	start();
	find_new(0x66, id);
	ATF_CHECK_EQ(0, daemon_connect(D, 50, id));
	n = fake.connect_dev.dev;
	ev(ENGINE_CONNECTED, n);
	ev_done(fake.connect_req, 0);
	run();
	check_reply(50, 0);
	no_more();

	/* Two watchers: each asked of the engine, replied to once it ends */
	ATF_CHECK_EQ(0, daemon_gatt_watch(D, 60, id, 5, 3, true));
	ATF_REQUIRE_EQ(1, fake.ngatt_watch_on);
	ATF_CHECK(fake.gatt_watch_dev == n && fake.gatt_watch_gen == 5 &&
	    fake.gatt_watch_handle == 3);
	r1 = fake.gatt_watch_req;
	ATF_CHECK_EQ(0, daemon_gatt_watch(D, 61, id, 5, 3, true));
	ATF_CHECK_EQ(2, fake.ngatt_watch_on);
	r2 = fake.gatt_watch_req;
	run();
	no_more();
	ev_done(r1, 0);
	ev_done(r2, 0);
	run();
	check_reply(60, 0);
	check_reply(61, 0);
	ev_value(n, 3, "hi", 2);
	ev_value(n, 4, "no", 2);		/* not watched */
	run();
	if ((e = next(DAEMON_VALUE)) != NULL) {
		ATF_CHECK(memcmp(e->device.id, id, DAEMON_ID_SIZE) == 0);
		ATF_CHECK(e->handle == 3 && e->value_len == 2 &&
		    memcmp(e->value, "hi", 2) == 0);
	}
	no_more();

	/* Off: the engine is told by the last; off again changes nothing */
	ATF_CHECK_EQ(0, daemon_gatt_watch(D, 62, id, 0, 3, false));
	run();
	check_reply(62, 0);
	ATF_CHECK_EQ(0, fake.ngatt_watch_off);
	ATF_CHECK_EQ(0, daemon_gatt_watch(D, 63, id, 0, 3, false));
	run();
	check_reply(63, 0);
	ATF_CHECK_EQ(1, fake.ngatt_watch_off);
	ATF_CHECK_EQ(3, fake.gatt_watch_handle);
	ATF_CHECK_EQ(0, daemon_gatt_watch(D, 64, id, 0, 3, false));
	run();
	check_reply(64, 0);
	ATF_CHECK_EQ(1, fake.ngatt_watch_off);
	ev_value(n, 3, "hi", 2);
	run();
	no_more();

	/* Failed: the engine's error as for reads, the watch taken back */
	ATF_CHECK_EQ(0, daemon_gatt_watch(D, 65, id, 5, 3, true));
	ev_done(fake.gatt_watch_req, ENOENT);
	run();
	check_reply(65, EINVAL);
	ATF_CHECK_EQ(0, daemon_gatt_watch(D, 66, id, 4, 3, true));
	ev_done(fake.gatt_watch_req, ESTALE);
	run();
	check_reply(66, ESTALE);
	ev_value(n, 3, "hi", 2);
	run();
	no_more();
	fake.gatt_watch_ret = EBUSY;
	ATF_CHECK_EQ(EBUSY, daemon_gatt_watch(D, 67, id, 5, 3, true));
	fake.gatt_watch_ret = 0;
	run();
	no_more();

	/* DAEMON_WATCHES_MAX handles; one more is EBUSY */
	for (i = 0; i < DAEMON_WATCHES_MAX; i++) {
		ATF_CHECK_EQ(0, daemon_gatt_watch(D, 100 + i, id, 5,
		    (uint16_t)(10 + i), true));
		ev_done(fake.gatt_watch_req, 0);
	}
	ATF_CHECK_EQ(EBUSY, daemon_gatt_watch(D, 99, id, 5, 9, true));
	run();
	for (i = 0; i < DAEMON_WATCHES_MAX; i++)
		check_reply(100 + i, 0);
	no_more();

	ATF_CHECK_EQ(0, daemon_gatt_watch(D, 69, id, 0, 10, false));
	run();
	check_reply(69, 0);

	/* Its client gone before the answer: no reply, taken back */
	ATF_CHECK_EQ(0, daemon_gatt_watch(D, 70, id, 5, 3, true));
	ATF_CHECK_EQ(0, daemon_cancel(D, 70));
	i = fake.ngatt_watch_off;
	ev_done(fake.gatt_watch_req, 0);
	run();
	no_more();
	ATF_CHECK_EQ(i + 1, fake.ngatt_watch_off);
	ATF_CHECK_EQ(3, fake.gatt_watch_handle);

	/* The link goes: one gatt-ended, though no record; an on waiting
	 * gets the engine's ENOTCONN, and nothing is taken back */
	ATF_CHECK_EQ(0, daemon_gatt_watch(D, 71, id, 5, 3, true));
	r1 = fake.gatt_watch_req;
	ev(ENGINE_DISCONNECTED, n);
	run();
	i = fake.ngatt_watch_off;
	ev_done(r1, ENOTCONN);
	run();
	if ((e = next(DAEMON_GATT_ENDED)) != NULL)
		ATF_CHECK(memcmp(e->device.id, id, DAEMON_ID_SIZE) == 0);
	check_reply(71, ENOTCONN);
	no_more();
	ATF_CHECK_EQ(i, fake.ngatt_watch_off);
	ev_value(n, 10, "hi", 2);
	run();
	no_more();
	/* Linked again: no watch is left over */
	ev(ENGINE_CONNECTED, n);
	ev(ENGINE_DISCONNECTED, n);
	run();
	ATF_CHECK_EQ(0, left(DAEMON_GATT_ENDED, NULL));

	/* A known device: gatt-ended as well as its device event */
	m = mouse_ready(0xa1);
	ATF_CHECK_EQ(0, daemon_gatt_watch(D, 80, a.id, 5, 3, true));
	ev_done(fake.gatt_watch_req, 0);
	run();
	check_reply(80, 0);
	ev(ENGINE_DISCONNECTED, m);
	run();
	if ((e = next(DAEMON_GATT_ENDED)) != NULL)
		ATF_CHECK(memcmp(e->device.id, a.id, DAEMON_ID_SIZE) == 0);
	if ((e = next(DAEMON_DEVICE)) != NULL)
		ATF_CHECK(!e->device.connected);
	no_more();

	/* The adapter goes: the watches with it */
	m = mouse_ready(0xa1);
	ATF_CHECK_EQ(0, daemon_gatt_watch(D, 81, a.id, 5, 3, true));
	ev_done(fake.gatt_watch_req, 0);
	run();
	check_reply(81, 0);
	ATF_CHECK_EQ(0, daemon_gatt_watch(D, 82, a.id, 5, 4, true));
	fake.id_error = ENXIO;
	fake.new_error = ENXIO;
	daemon_check(D);
	run();
	check_reply(82, ENXIO);
	ATF_CHECK_EQ(1, left(DAEMON_GATT_ENDED, a.id));
	stop();
}

/*
 * Task F6b2c: the device's layout changes.  One gatt-changed, though no
 * record; an on still waiting gets the engine's ESTALE and nothing is
 * taken back; the link stays, and a new watch counts from nothing.
 */
ATF_TC_WITHOUT_HEAD(gatt_changed);
ATF_TC_BODY(gatt_changed, tc)
{
	struct device_store_device a;
	const struct daemon_event *e;
	uint8_t id[DAEMON_ID_SIZE];
	uint32_t n, r;
	int on, off;

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	start();
	find_new(0x66, id);
	ATF_CHECK_EQ(0, daemon_connect(D, 50, id));
	n = fake.connect_dev.dev;
	ev(ENGINE_CONNECTED, n);
	ev_done(fake.connect_req, 0);
	run();
	check_reply(50, 0);
	no_more();

	ATF_CHECK_EQ(0, daemon_gatt_watch(D, 60, id, 5, 3, true));
	ev_done(fake.gatt_watch_req, 0);
	run();
	check_reply(60, 0);
	ATF_CHECK_EQ(0, daemon_gatt_watch(D, 61, id, 5, 4, true));
	r = fake.gatt_watch_req;
	off = fake.ngatt_watch_off;
	ev(ENGINE_GATT_CHANGED, n);	/* told first, as le_gatt.c does */
	ev_done(r, ESTALE);
	run();
	if ((e = next(DAEMON_GATT_CHANGED)) != NULL)
		ATF_CHECK(memcmp(e->device.id, id, DAEMON_ID_SIZE) == 0);
	check_reply(61, ESTALE);
	no_more();
	ATF_CHECK_EQ(off, fake.ngatt_watch_off);	/* the engine's own */
	ev_value(n, 3, "hi", 2);
	run();
	no_more();

	/* Still linked: watched again from nothing, and taken off by one */
	on = fake.ngatt_watch_on;
	ATF_CHECK_EQ(0, daemon_gatt_watch(D, 62, id, 6, 3, true));
	ATF_CHECK_EQ(on + 1, fake.ngatt_watch_on);
	ev_done(fake.gatt_watch_req, 0);
	run();
	check_reply(62, 0);
	ev_value(n, 3, "hi", 2);
	run();
	ATF_CHECK_EQ(1, left(DAEMON_VALUE, id));
	ATF_CHECK_EQ(0, daemon_gatt_watch(D, 63, id, 0, 3, false));
	run();
	check_reply(63, 0);
	ATF_CHECK_EQ(off + 1, fake.ngatt_watch_off);

	/* Nobody watching: nothing told */
	ev(ENGINE_GATT_CHANGED, n);
	run();
	no_more();
	stop();
}

/*
 * A device only found by a scan: connected without a key or a record,
 * its layout listed and read; the engine's errors as the client's
 * (task F6b1, D169).
 */
ATF_TC_WITHOUT_HEAD(gatt_found);
ATF_TC_BODY(gatt_found, tc)
{
	struct device_store_device a;
	const struct daemon_event *e;
	const struct engine_attr *at;
	uint8_t id[DAEMON_ID_SIZE], none[DAEMON_ID_SIZE];
	struct engine_event *v;
	uint32_t n, gen;
	size_t na;
	int i;

	mkrec(&a, 0xa1, true, false, "Mouse");
	preload(&a);
	start();
	find_new(0x66, id);
	ATF_CHECK_EQ(0, daemon_connect(D, 50, id));
	ATF_REQUIRE_EQ(1, fake.nconnect);
	ATF_CHECK(!fake.connect_dev.key.present);
	n = fake.connect_dev.dev;
	ev(ENGINE_CONNECTED, n);
	ev_done(fake.connect_req, 0);
	run();
	check_reply(50, 0);
	no_more();			/* not known: no device event */

	/* The layout: asked of the engine, given once it is known */
	ATF_CHECK(daemon_gatt_attrs(D, id, &na, &gen) == NULL);
	ATF_CHECK_EQ(0, daemon_gatt_list(D, 51, id));
	ATF_REQUIRE_EQ(1, fake.ngatt_list);
	ATF_CHECK_EQ(n, fake.gatt_list_dev);
	fake.gen = 5;
	fake.nattrs = 2;
	fake.attrs[0].type = ENGINE_ATTR_SERVICE;
	fake.attrs[0].handle = 1;
	fake.attrs[1].type = ENGINE_ATTR_CHARACTERISTIC;
	fake.attrs[1].handle = 3;
	ev_done(fake.gatt_list_req, 0);
	run();
	check_reply(51, 0);
	at = daemon_gatt_attrs(D, id, &na, &gen);
	ATF_REQUIRE(at != NULL);
	ATF_CHECK(na == 2 && gen == 5 && at[1].handle == 3);

	/* A read: one reply, with the value */
	ATF_CHECK_EQ(0, daemon_gatt_read(D, 52, id, 5, 3));
	ATF_REQUIRE_EQ(1, fake.ngatt_read);
	ATF_CHECK(fake.gatt_read_dev == n && fake.gatt_read_gen == 5 &&
	    fake.gatt_read_handle == 3);
	v = mk(ENGINE_GATT_VALUE, n);
	v->req = fake.gatt_read_req;
	v->report.len = 3;
	memcpy(v->report.data, "abc", 3);
	fake_event(v);
	ev_done(fake.gatt_read_req, 0);
	run();
	if ((e = next(DAEMON_REPLY)) != NULL) {
		ATF_CHECK(e->req == 52 && e->error == 0);
		ATF_CHECK(e->value_len == 3 &&
		    memcmp(e->value, "abc", 3) == 0);
	}
	no_more();

	/* The engine's errors */
	ATF_CHECK_EQ(0, daemon_gatt_read(D, 53, id, 5, 2));
	ev_done(fake.gatt_read_req, ENOENT);		/* no such handle */
	run();
	check_reply(53, EINVAL);
	ATF_CHECK_EQ(0, daemon_gatt_read(D, 54, id, 4, 3));
	ev_done(fake.gatt_read_req, ESTALE);
	run();
	check_reply(54, ESTALE);
	ATF_CHECK_EQ(0, daemon_gatt_read(D, 55, id, 5, 3));
	ev_done(fake.gatt_read_req, EPERM);		/* HID */
	run();
	check_reply(55, EPERM);
	ATF_CHECK_EQ(0, daemon_gatt_read(D, 56, id, 5, 3));
	v = mk(ENGINE_DONE, 0);
	v->req = fake.gatt_read_req;
	v->error = EIO;
	v->reason = 0x0a;			/* the device's */
	fake_event(v);
	run();
	if ((e = next(DAEMON_REPLY)) != NULL)
		ATF_CHECK(e->req == 56 && e->error == EIO && e->code == 0x0a);

	/* A write: its arguments to the engine, its end, its errors (F6b2a) */
	ATF_CHECK_EQ(0, daemon_gatt_write(D, 61, id, 5, 3,
	    (const uint8_t *)"xy", 2, true));
	ATF_REQUIRE_EQ(1, fake.ngatt_write);
	ATF_CHECK(fake.gatt_write_dev == n && fake.gatt_write_gen == 5 &&
	    fake.gatt_write_handle == 3 && fake.gatt_write_response);
	ATF_CHECK(fake.gatt_write_len == 2 &&
	    memcmp(fake.gatt_write_value, "xy", 2) == 0);
	ev_done(fake.gatt_write_req, 0);
	run();
	if ((e = next(DAEMON_REPLY)) != NULL)
		ATF_CHECK(e->req == 61 && e->error == 0 && e->value_len == 0);
	ATF_CHECK_EQ(0, daemon_gatt_write(D, 62, id, 5, 3, NULL, 0, false));
	ATF_CHECK(fake.gatt_write_len == 0 && !fake.gatt_write_response);
	ev_done(fake.gatt_write_req, EMSGSIZE);		/* too long */
	run();
	check_reply(62, EINVAL);
	ATF_CHECK_EQ(0, daemon_gatt_write(D, 63, id, 5, 3, NULL, 0, true));
	ev_done(fake.gatt_write_req, EPERM);
	run();
	check_reply(63, EPERM);
	ATF_CHECK_EQ(0, daemon_gatt_write(D, 64, id, 5, 3, NULL, 0, true));
	v = mk(ENGINE_DONE, 0);
	v->req = fake.gatt_write_req;
	v->error = EIO;
	v->reason = 0x03;			/* Write Not Permitted */
	fake_event(v);
	run();
	if ((e = next(DAEMON_REPLY)) != NULL)
		ATF_CHECK(e->req == 64 && e->error == EIO && e->code == 0x03);
	no_more();

	/* Not connected, or no such device */
	ATF_CHECK_EQ(0, daemon_gatt_list(D, 57, a.id));
	run();
	check_reply(57, ENOTCONN);
	memset(none, 0x99, sizeof(none));
	ATF_CHECK_EQ(0, daemon_gatt_read(D, 58, none, 5, 3));
	run();
	check_reply(58, ENOENT);
	ATF_CHECK_EQ(0, daemon_gatt_write(D, 65, a.id, 5, 3, NULL, 0, true));
	run();
	check_reply(65, ENOTCONN);
	ATF_CHECK_EQ(4, fake.ngatt_write);
	ATF_CHECK_EQ(1, fake.ngatt_list);

	/*
	 * Disconnected at once: it is on no reconnect list.  As le.c does,
	 * the engine answers the request and sends no ENGINE_DISCONNECTED
	 * (le_disconnect()); the link is down all the same, so a connect
	 * asks the engine again (K382).
	 */
	ATF_CHECK_EQ(0, daemon_disconnect(D, 59, id));
	ATF_CHECK_EQ(1, fake.ndisconnect);
	ATF_CHECK_EQ(n, fake.disconnect_dev);
	ev_done(fake.disconnect_req, 0);
	run();
	check_reply(59, 0);
	ATF_CHECK_EQ(0, daemon_gatt_list(D, 60, id));	/* still found */
	run();
	check_reply(60, ENOTCONN);
	no_more();
	i = fake.nconnect;
	ATF_CHECK_EQ(0, daemon_connect(D, 61, id));
	ATF_CHECK_EQ(i + 1, fake.nconnect);
	run();
	no_more();				/* waits for the link */
	stop();
}

/* The adapter goes while a write waits: it is answered (F6b2a). */
/*
 * A daemon_new() that fails early closes nothing it did not open: once
 * it closed descriptor 0, its kqueue not yet made (review, A2).
 */
ATF_TC_WITHOUT_HEAD(new_fails_early);
ATF_TC_BODY(new_fails_early, tc)
{
	char adapter[64];
	int fd;

	if (fcntl(0, F_GETFD) < 0) {
		ATF_REQUIRE((fd = open("/dev/null", O_RDONLY)) >= 0);
		ATF_REQUIRE_EQ(0, fd);
	}
	memset(adapter, 'u', sizeof(adapter) - 1);
	adapter[sizeof(adapter) - 1] = '\0';	/* too long a name */
	errno = 0;
	ATF_CHECK(daemon_new(adapter, -1, NULL, collect, NULL) == NULL);
	ATF_CHECK_EQ(EINVAL, errno);
	ATF_CHECK(fcntl(0, F_GETFD) >= 0);
}

ATF_TC_WITHOUT_HEAD(gatt_write_adapter_gone);
ATF_TC_BODY(gatt_write_adapter_gone, tc)
{
	uint8_t id[DAEMON_ID_SIZE];
	uint32_t n;

	start();
	find_new(0x66, id);
	ATF_CHECK_EQ(0, daemon_connect(D, 50, id));
	n = fake.connect_dev.dev;
	ev(ENGINE_CONNECTED, n);
	ev_done(fake.connect_req, 0);
	run();
	check_reply(50, 0);
	ATF_CHECK_EQ(0, daemon_gatt_write(D, 51, id, 5, 3,
	    (const uint8_t *)"x", 1, true));
	ATF_REQUIRE_EQ(1, fake.ngatt_write);
	fake.id_error = fake.new_error = ENXIO;
	daemon_check(D);
	run();
	check_reply(51, ENXIO);
	stop();
}

ATF_TC_WITHOUT_HEAD(connecting);
ATF_TC_BODY(connecting, tc)
{
	struct device_store_device a, b;
	const struct daemon_event *e;
	uint8_t id[DAEMON_ID_SIZE];
	uint32_t n, nb;

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	mkrec(&b, 0xb2, true, false, "Sensor");	/* not reconnected */
	preload(&b);
	start();
	n = num_of(0xa1);
	ev(ENGINE_KEY_REFUSED, n);
	run();
	if ((e = next(DAEMON_DEVICE)) != NULL)
		ATF_CHECK(e->device.key_refused);
	ATF_CHECK(!listed(0xa1));
	/* The engine is asked, with the key; no reply before it is done. */
	ATF_CHECK_EQ(0, daemon_connect(D, 40, a.id));
	ATF_REQUIRE_EQ(1, fake.nconnect);
	ATF_CHECK_EQ(n, fake.connect_dev.dev);
	ATF_CHECK_EQ(0xa1, fake.connect_dev.addr[0]);
	ATF_CHECK(fake.connect_dev.key.present);
	ATF_CHECK_EQ(0x40 + 0xa1, fake.connect_dev.key.ltk[0]);
	run();
	no_more();
	ev(ENGINE_CONNECTED, n);
	ev(ENGINE_SECURED, n);
	ev_done(fake.connect_req, 0);
	run();
	if ((e = next(DAEMON_DEVICE)) != NULL)		/* connected */
		ATF_CHECK(e->device.connected);
	/* The key worked: it is no longer refused, and reconnects. */
	if ((e = next(DAEMON_DEVICE)) != NULL)
		ATF_CHECK(!e->device.key_refused);
	check_reply(40, 0);
	ATF_CHECK(listed(0xa1));
	no_more();
	/* Already connected and secured: at once, the engine not asked. */
	ATF_CHECK_EQ(0, daemon_connect(D, 41, a.id));
	run();
	check_reply(41, 0);
	ATF_CHECK_EQ(1, fake.nconnect);
	/* A device that never answers is unreachable. */
	ATF_CHECK_EQ(0, daemon_connect(D, 42, b.id));
	ATF_REQUIRE_EQ(2, fake.nconnect);
	nb = fake.connect_dev.dev;
	ATF_CHECK(nb != n);
	ev_done(fake.connect_req, ETIMEDOUT);
	run();
	check_reply(42, ENOTCONN);
	ATF_CHECK_EQ(0, daemon_connect(D, 43, b.id));
	ev_done(fake.connect_req, EHOSTDOWN);
	run();
	check_reply(43, ENOTCONN);
	/* Its key refused: rejected. */
	ATF_CHECK_EQ(0, daemon_connect(D, 44, b.id));
	ev_done(fake.connect_req, EAUTH);
	run();
	check_reply(44, EAUTH);
	/* Cancelled: the engine's request ends, and the reply says so. */
	ATF_CHECK_EQ(0, daemon_connect(D, 45, b.id));
	ATF_CHECK_EQ(0, daemon_cancel(D, 45));
	ATF_CHECK_EQ(1, fake.ncancel);
	ATF_CHECK_EQ(fake.connect_req, fake.cancel_req);
	ev_done(fake.connect_req, ECANCELED);
	run();
	check_reply(45, ECANCELED);
	ATF_CHECK_EQ(ENOENT, daemon_cancel(D, 45));
	ATF_CHECK_EQ(5, fake.nconnect);
	/* Unknown: no-device.  A found one connects: gatt_found (F6b1). */
	memset(id, 0x99, sizeof(id));
	ATF_CHECK_EQ(0, daemon_connect(D, 46, id));
	run();
	check_reply(46, ENOENT);
	ATF_CHECK_EQ(5, fake.nconnect);
	no_more();
	stop();
}

/*
 * disconnect: off the reconnect list first, the link ended only once
 * that list is set; kept away until connect, or until a restart.
 */
ATF_TC_WITHOUT_HEAD(disconnecting);
ATF_TC_BODY(disconnecting, tc)
{
	struct device_store_device a, b;
	const struct daemon_event *e;
	uint32_t n, first;
	int r0;

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	mkrec(&b, 0xb2, true, false, "Keyboard");
	preload(&b);
	start();
	n = mouse_ready(0xa1);
	fb_record(&FB[0], BTHID_OP_READY, 0, 0, NULL, 0);
	run();
	r0 = fake.nreconnect;
	ATF_CHECK_EQ(0, daemon_disconnect(D, 50, a.id));
	run();
	check_reply(50, 0);
	ATF_CHECK_EQ(r0 + 1, fake.nreconnect);
	ATF_CHECK(!listed(0xa1));
	ATF_CHECK_EQ(0, fake.ndisconnect);	/* not before the list is set */
	ev_done(fake.reconnect_req, 0);
	run();
	ATF_CHECK_EQ(1, fake.ndisconnect);
	ATF_CHECK_EQ(n, fake.disconnect_dev);
	/*
	 * As le.c does: the request ends, and no ENGINE_DISCONNECTED
	 * follows.  The link is down all the same (K216).
	 */
	ev_done(fake.disconnect_req, 0);
	run();
	if ((e = next(DAEMON_DEVICE)) != NULL)
		ATF_CHECK(!e->device.connected);
	ATF_REQUIRE(FB[0].nlink > 0);
	ATF_CHECK_EQ(0, FB[0].link[FB[0].nlink - 1]);
	no_more();
	/* Another list, for another device, still leaves it out. */
	ATF_CHECK_EQ(0, daemon_device_set(D, 51, b.id, NULL, 0, 1));
	run();
	(void)next(DAEMON_DEVICE);
	check_reply(51, 0);
	ATF_CHECK(listed(0xb2));
	ATF_CHECK(!listed(0xa1));
	ev_done(fake.reconnect_req, 0);
	run();
	ATF_CHECK_EQ(1, fake.ndisconnect);	/* nothing more to end */
	/* connect: back on the list, and asked for. */
	ATF_CHECK_EQ(0, daemon_connect(D, 52, a.id));
	ATF_CHECK(listed(0xa1));
	ATF_CHECK_EQ(1, fake.nconnect);
	ev(ENGINE_CONNECTED, n);
	ev(ENGINE_SECURED, n);
	ev_done(fake.connect_req, 0);
	run();
	(void)next(DAEMON_DEVICE);
	check_reply(52, 0);
	no_more();
	/*
	 * A list replaced before it was set: the one it was replaced by
	 * ends the link, when that one is set.
	 */
	ATF_CHECK_EQ(0, daemon_disconnect(D, 53, a.id));
	first = fake.reconnect_req;
	ATF_CHECK_EQ(0, daemon_device_set(D, 54, b.id, NULL, 0, 0));
	ATF_CHECK(first != fake.reconnect_req);
	ATF_CHECK_EQ(0, (int)fake.nlist);
	ev_done(first, ECANCELED);
	run();
	check_reply(53, 0);
	(void)next(DAEMON_DEVICE);
	check_reply(54, 0);
	ATF_CHECK_EQ(1, fake.ndisconnect);
	ev_done(fake.reconnect_req, 0);
	run();
	ATF_CHECK_EQ(2, fake.ndisconnect);
	ATF_CHECK_EQ(n, fake.disconnect_dev);
	ev_done(fake.disconnect_req, 0);
	run();
	if ((e = next(DAEMON_DEVICE)) != NULL)
		ATF_CHECK(!e->device.connected);
	/* Connected no more: connect asks the engine again. */
	ATF_CHECK_EQ(0, daemon_connect(D, 57, a.id));
	ATF_CHECK_EQ(2, fake.nconnect);
	ev_done(fake.connect_req, ECANCELED);
	run();
	check_reply(57, ECANCELED);
	/* Disconnect waits for no link; unknown: no-device. */
	ATF_CHECK_EQ(0, daemon_disconnect(D, 55, b.id));
	run();
	check_reply(55, 0);
	{
		uint8_t id[DAEMON_ID_SIZE];

		memset(id, 0x99, sizeof(id));
		ATF_CHECK_EQ(0, daemon_disconnect(D, 56, id));
		run();
		check_reply(56, ENOENT);
	}
	no_more();
	/* A restart forgets that it was kept away. */
	stop();
	start();
	ATF_CHECK(listed(0xa1));
	stop();
}

/*
 * device-set: reconnect and alias saved; an open link left as it is;
 * both last across a restart and a pairing again; an empty alias
 * removes it; forget takes the record with them.
 */
ATF_TC_WITHOUT_HEAD(device_settings);
ATF_TC_BODY(device_settings, tc)
{
	struct device_store_device a, r;
	struct daemon_device list[4];
	const struct daemon_event *e;
	char name[DEVICE_STORE_NAME_SIZE];
	uint8_t id[DAEMON_ID_SIZE];
	uint32_t n;
	int r0;

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	start();
	(void)mouse_ready(0xa1);
	r0 = fake.nreconnect;
	/* Off: saved, off the list, the link left open. */
	ATF_CHECK_EQ(0, daemon_device_set(D, 60, a.id, NULL, 0, 0));
	run();
	if ((e = next(DAEMON_DEVICE)) != NULL) {
		ATF_CHECK(!e->device.reconnect);
		ATF_CHECK(e->device.connected);
	}
	check_reply(60, 0);
	ATF_CHECK_EQ(r0 + 1, fake.nreconnect);
	ATF_CHECK(!listed(0xa1));
	ATF_CHECK_EQ(0, fake.ndisconnect);
	read_rec(a.id, &r);
	ATF_CHECK_EQ(0, r.reconnect);
	ATF_CHECK(r.ltk.have);
	/* The same again: the list is not set again. */
	ATF_CHECK_EQ(0, daemon_device_set(D, 61, a.id, NULL, 0, 0));
	run();
	(void)next(DAEMON_DEVICE);
	check_reply(61, 0);
	ATF_CHECK_EQ(r0 + 1, fake.nreconnect);
	/* An alias: saved and listed; the device's own name is kept. */
	ATF_CHECK_EQ(0, daemon_device_set(D, 62, a.id,
	    (const uint8_t *)"Desk", 4, -1));
	run();
	if ((e = next(DAEMON_DEVICE)) != NULL) {
		ATF_CHECK_EQ(4, (int)e->device.alias_len);
		ATF_CHECK(memcmp(e->device.alias, "Desk", 4) == 0);
		ATF_CHECK_EQ(5, (int)e->device.name_len);
		ATF_CHECK(memcmp(e->device.name, "Mouse", 5) == 0);
		ATF_CHECK(!e->device.reconnect);
	}
	check_reply(62, 0);
	read_rec(a.id, &r);
	ATF_CHECK_EQ(4, (int)r.alias_len);
	ATF_CHECK_EQ(0, r.reconnect);
	no_more();
	/* Both last across a restart. */
	stop();
	start();
	ATF_CHECK(!listed(0xa1));
	ATF_REQUIRE_EQ(1, (int)daemon_devices(D, list, 4));
	ATF_CHECK_EQ(4, (int)list[0].alias_len);
	ATF_CHECK(!list[0].reconnect);
	/* Pairing again keeps them, with the new key. */
	ATF_CHECK_EQ(0, daemon_pair(D, 63, a.id, true, true));
	n = fake.pair_dev.dev;
	ev(ENGINE_CONNECTED, n);
	ev_keys(fake.pair_req, n, 0x55);
	ev(ENGINE_SECURED, n);
	ev_done(fake.pair_req, 0);
	run();
	iE = nE;
	read_rec(a.id, &r);
	ATF_CHECK_EQ(0x55, r.ltk.key[0]);
	ATF_CHECK_EQ(0, r.reconnect);
	ATF_CHECK_EQ(4, (int)r.alias_len);
	ATF_CHECK(!listed(0xa1));
	/* An empty alias removes it. */
	ATF_CHECK_EQ(0, daemon_device_set(D, 64, a.id,
	    (const uint8_t *)"", 0, -1));
	run();
	if ((e = next(DAEMON_DEVICE)) != NULL)
		ATF_CHECK_EQ(0, (int)e->device.alias_len);
	check_reply(64, 0);
	read_rec(a.id, &r);
	ATF_CHECK_EQ(0, (int)r.alias_len);
	/* Unknown: no-device; a setting that is not 0 or 1: refused. */
	memset(id, 0x99, sizeof(id));
	ATF_CHECK_EQ(0, daemon_device_set(D, 65, id, NULL, 0, 1));
	run();
	check_reply(65, ENOENT);
	ATF_CHECK_EQ(EINVAL, daemon_device_set(D, 66, a.id, NULL, 0, 2));
	ATF_CHECK_EQ(EINVAL, daemon_device_set(D, 67, a.id,
	    (const uint8_t *)"x", DEVICE_STORE_NAME_MAX + 1, -1));
	/* forget: the record goes, and its settings with it. */
	ATF_CHECK_EQ(0, daemon_forget(D, 68, a.id));
	run();
	(void)next(DAEMON_DEVICE);
	check_reply(68, 0);
	file_of(a.id, name);
	ATF_CHECK(faccessat(dirfd_, name, F_OK, 0) != 0);
	no_more();
	stop();
}

/* A file in the adapter's directory, as the daemon's user would have it. */
static void
put_file(const char *name, const char *text)
{
	char path[64];
	int fd;

	if (mkdir(DIR_NAME, 0700) != 0)
		ATF_REQUIRE_EQ(EEXIST, errno);
	(void)snprintf(path, sizeof(path), "%s/%s", DIR_NAME, name);
	ATF_REQUIRE((fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600)) >=
	    0);
	ATF_REQUIRE_EQ((ssize_t)strlen(text), write(fd, text, strlen(text)));
	close(fd);
}

static void
get_file(const char *name, char *buf, size_t size)
{
	ssize_t n;
	int fd;

	ATF_REQUIRE((fd = openat(dirfd_, name, O_RDONLY)) >= 0);
	ATF_REQUIRE((n = read(fd, buf, size - 1)) >= 0);
	buf[n] = '\0';
	close(fd);
}

static void
check_adapter_event(bool removed, bool on, const char *name)
{
	const struct daemon_event *e;

	if ((e = next(DAEMON_ADAPTER)) == NULL)
		return;
	ATF_CHECK_EQ(removed, e->removed);
	ATF_CHECK_EQ(0xcc, e->adapter.addr[0]);
	if (removed)
		return;
	ATF_CHECK_EQ(on, e->adapter.on);
	if (name != NULL)
		ATF_CHECK_STREQ(name, e->adapter.name);
}

/*
 * Task E6b: the adapter's name, saved in its file, before local_name;
 * cleared, local_name or the engine's own again (D123).
 */
ATF_TC_WITHOUT_HEAD(adapter_name);
ATF_TC_BODY(adapter_name, tc)
{
	struct daemon_adapter ad;
	char buf[256];
	uint8_t long_name[DEVICE_STORE_NAME_MAX + 1];

	start_named("Conf name");
	ATF_CHECK_STREQ("Conf name", fake.name);
	ATF_REQUIRE(daemon_adapter(D, &ad));
	ATF_CHECK_STREQ("Conf name", ad.name);
	ATF_CHECK_STREQ("ubt0", ad.unit);
	ATF_CHECK(ad.on);
	ev_done(fake.start_req, 0);
	run();
	ATF_CHECK_EQ(0, daemon_adapter_set(D, 10,
	    (const uint8_t *)"Desk 1", 6, -1));
	run();
	check_adapter_event(false, true, "Desk 1");
	check_reply(10, 0);
	ATF_CHECK_STREQ("Desk 1", fake.name);	/* for links from now on */
	get_file("adapter", buf, sizeof(buf));
	ATF_CHECK_STREQ("bluetooth-adapter 0\nname Desk%201\nend\n", buf);
	no_more();
	stop();

	/* Saved: it wins over local_name after a restart. */
	start_named("Conf name");
	ATF_CHECK_STREQ("Desk 1", fake.name);
	ATF_REQUIRE(daemon_adapter(D, &ad));
	ATF_CHECK_STREQ("Desk 1", ad.name);
	/* Cleared: local_name again, and the file says nothing. */
	ATF_CHECK_EQ(0, daemon_adapter_set(D, 11, (const uint8_t *)"", 0,
	    -1));
	run();
	check_adapter_event(false, true, "Conf name");
	check_reply(11, 0);
	ATF_CHECK_STREQ("Conf name", fake.name);
	get_file("adapter", buf, sizeof(buf));
	ATF_CHECK_STREQ("bluetooth-adapter 0\nend\n", buf);
	/* What could never be saved. */
	memset(long_name, 'a', sizeof(long_name));
	ATF_CHECK_EQ(EINVAL, daemon_adapter_set(D, 12, long_name,
	    sizeof(long_name), -1));
	ATF_CHECK_EQ(EINVAL, daemon_adapter_set(D, 13,
	    (const uint8_t *)"a\0b", 3, -1));
	ATF_CHECK_EQ(EINVAL, daemon_adapter_set(D, 14, NULL, 0, 2));
	run();
	no_more();
	stop();

	/* No local_name: set and cleared, the engine's own again. */
	start_named(NULL);
	ATF_CHECK_EQ(0, daemon_adapter_set(D, 15, (const uint8_t *)"X", 1,
	    -1));
	ATF_CHECK_STREQ("X", fake.name);
	ATF_CHECK_EQ(0, daemon_adapter_set(D, 16, (const uint8_t *)"", 0,
	    -1));
	ATF_CHECK_STREQ("host (ubt0)", fake.name);
	ATF_REQUIRE(daemon_adapter(D, &ad));
	ATF_CHECK_STREQ("host (ubt0)", ad.name);
	discard = true;
	run();
	stop();

	/* A damaged file: put aside, local_name used. */
	put_file("adapter", "bluetooth-adapter 0\nname\nend\n");
	start_named("Conf name");
	ATF_CHECK_STREQ("Conf name", fake.name);
	ATF_CHECK_EQ(0, faccessat(dirfd_, "adapter.damaged", F_OK, 0));
	ATF_CHECK_EQ(-1, faccessat(dirfd_, "adapter", F_OK, 0));
	stop();

	/* A newer version's file: left alone, and not replaced. */
	put_file("adapter", "bluetooth-adapter 2\nname Later\nend\n");
	start_named("Conf name");
	ATF_CHECK_STREQ("Conf name", fake.name);
	ATF_CHECK_EQ(0, daemon_adapter_set(D, 17, (const uint8_t *)"Y", 1,
	    -1));
	run();
	check_reply(17, EEXIST);
	get_file("adapter", buf, sizeof(buf));
	ATF_CHECK_STREQ("bluetooth-adapter 2\nname Later\nend\n", buf);
	ATF_CHECK_STREQ("Conf name", fake.name);
	no_more();
	stop();

	/* No adapter: nothing to set. */
	start_named(NULL);
	ev_done(fake.start_req, 0);
	run();
	fake.id_error = fake.new_error = ENXIO;
	daemon_check(D);
	ATF_CHECK(!daemon_adapter(D, &ad));
	ATF_CHECK_EQ(0, daemon_adapter_set(D, 18, (const uint8_t *)"Z", 1,
	    0));
	run();
	check_adapter_event(true, false, NULL);
	check_reply(18, ENXIO);
	no_more();
	stop();
}

/*
 * Task E6b: the adapter off until restart (D123).  What waits ends, the list
 * is emptied before links are ended, radio requests are refused, and it
 * stays off when the adapter comes back; on sets the list again.
 */
ATF_TC_WITHOUT_HEAD(adapter_off);
ATF_TC_BODY(adapter_off, tc)
{
	struct device_store_device a, b, c;
	struct daemon_adapter ad;
	const struct daemon_event *e;
	uint32_t n, pair_req, connect_req;
	int r0;

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	mkrec(&b, 0xb2, true, false, "Keyboard");
	preload(&b);
	mkrec(&c, 0xc3, false, false, "New");
	preload(&c);
	start();
	n = mouse_ready(0xa1);
	fb_record(&FB[0], BTHID_OP_READY, 0, 0, NULL, 0);
	run();
	ATF_CHECK_EQ(0, daemon_connect(D, 20, b.id));
	connect_req = fake.connect_req;
	ATF_CHECK_EQ(0, daemon_pair(D, 21, c.id, true, false));
	pair_req = fake.pair_req;
	r0 = fake.nreconnect;
	ATF_CHECK_EQ(0, daemon_adapter_set(D, 22, NULL, 0, 0));
	ATF_CHECK_EQ(2, fake.ncancel);		/* the pair and the connect */
	ATF_CHECK_EQ(r0 + 1, fake.nreconnect);
	ATF_CHECK_EQ(0, (int)fake.nlist);	/* emptied */
	ATF_CHECK_EQ(0, fake.ndisconnect);	/* not before it is set */
	run();
	check_adapter_event(false, false, NULL);
	check_reply(22, 0);
	ev_done(pair_req, ECANCELED);
	ev_done(connect_req, ECANCELED);
	run();
	check_reply(21, ENETDOWN);
	check_reply(20, ENETDOWN);
	ev_done(fake.reconnect_req, 0);
	run();
	ATF_CHECK_EQ(1, fake.ndisconnect);
	ATF_CHECK_EQ(n, fake.disconnect_dev);
	ev_done(fake.disconnect_req, 0);
	run();
	if ((e = next(DAEMON_DEVICE)) != NULL)
		ATF_CHECK(!e->device.connected);
	ATF_REQUIRE(FB[0].nlink > 0);
	ATF_CHECK_EQ(0, FB[0].link[FB[0].nlink - 1]);
	no_more();

	/* Off: radio requests refused; stopping a scan is not. */
	ATF_CHECK_EQ(ENETDOWN, daemon_scan(D, 23, true));
	ATF_CHECK_EQ(0, daemon_connect(D, 24, b.id));
	ATF_CHECK_EQ(0, daemon_pair(D, 25, c.id, true, false));
	ATF_CHECK_EQ(1, fake.nconnect);
	ATF_CHECK_EQ(1, fake.npair);
	ATF_CHECK_EQ(0, daemon_scan(D, 26, false));
	ev_done(fake.scan_req, 0);
	run();
	check_reply(24, ENETDOWN);
	check_reply(25, ENETDOWN);
	check_reply(26, 0);
	/* A device set to reconnect: still nobody in the list. */
	ATF_CHECK_EQ(0, daemon_device_set(D, 27, b.id, NULL, 0, 1));
	ATF_CHECK_EQ(0, (int)fake.nlist);
	run();
	(void)next(DAEMON_DEVICE);
	check_reply(27, 0);
	/* Saying off again changes nothing. */
	r0 = fake.nreconnect;
	ATF_CHECK_EQ(0, daemon_adapter_set(D, 28, NULL, 0, 0));
	ATF_CHECK_EQ(r0, fake.nreconnect);
	run();
	check_reply(28, 0);
	no_more();

	/* The adapter goes and comes back: still off. */
	fake.id_error = fake.new_error = ENXIO;
	daemon_check(D);
	fake.id_error = fake.new_error = 0;
	fake.node_id = fake.now_id = 0x11;
	daemon_check(D);
	ATF_REQUIRE(fake.live);
	ev_done(fake.start_req, 0);
	run();
	check_adapter_event(true, false, NULL);
	check_adapter_event(false, false, NULL);
	ATF_CHECK_EQ(0, (int)fake.nlist);
	ATF_REQUIRE(daemon_adapter(D, &ad));
	ATF_CHECK(!ad.on);
	no_more();

	/* On: the list again, with both. */
	ATF_CHECK_EQ(0, daemon_adapter_set(D, 30, NULL, 0, 1));
	ATF_CHECK_EQ(2, (int)fake.nlist);
	run();
	check_adapter_event(false, true, NULL);
	check_reply(30, 0);
	r0 = fake.nreconnect;
	ATF_CHECK_EQ(0, daemon_adapter_set(D, 31, NULL, 0, 1));
	ATF_CHECK_EQ(r0, fake.nreconnect);
	run();
	check_reply(31, 0);
	no_more();

	/* Off, then a restart: on again, for it was never saved. */
	ATF_CHECK_EQ(0, daemon_adapter_set(D, 32, NULL, 0, 0));
	discard = true;
	run();
	stop();
	start();
	ATF_REQUIRE(daemon_adapter(D, &ad));
	ATF_CHECK(ad.on);
	ATF_CHECK_EQ(2, (int)fake.nlist);
	stop();
}

/* Task E6b: refresh checks at once, at most once a second (D123). */
ATF_TC_WITHOUT_HEAD(refreshing);
ATF_TC_BODY(refreshing, tc)
{
	int ids;

	start();
	ids = fake.nid;
	ATF_CHECK_EQ(0, daemon_refresh(D, 40, "adapters"));
	ATF_CHECK_EQ(ids + 1, fake.nid);
	run();
	check_reply(40, 0);
	/* Rebuilt: seen at once, not within 5 seconds. */
	fake.now_id = fake.node_id = 0x21;
	now_++;
	ATF_CHECK_EQ(0, daemon_refresh(D, 41, "resume"));
	ATF_CHECK_EQ(ids + 2, fake.nid);
	ATF_CHECK_EQ(1, fake.nfree);
	ATF_CHECK_EQ(2, fake.nnew);
	run();
	check_adapter_event(true, false, NULL);
	check_adapter_event(false, true, NULL);
	check_reply(41, 0);
	/* The same second: answered, not checked. */
	fake.now_id = fake.node_id = 0x22;
	ATF_CHECK_EQ(0, daemon_refresh(D, 42, "adapters"));
	ATF_CHECK_EQ(ids + 2, fake.nid);
	ATF_CHECK_EQ(1, fake.nfree);
	run();
	check_reply(42, 0);
	now_++;
	ATF_CHECK_EQ(0, daemon_refresh(D, 43, "adapters"));
	ATF_CHECK_EQ(2, fake.nfree);
	iE = nE;
	stop();
}


/* --- The Classic engine beside it (task G2a) --- */

static uint32_t found_class = 0x240404;	/* K276's speaker */

static struct engine_event *
mk_classic(uint8_t b, const char *name)
{
	struct engine_event *f = mk(ENGINE_FOUND, 0);

	f->found.classic = true;
	f->found.has_class = true;
	f->found.class_of_device = found_class;
	f->found.addr_type = ENGINE_ADDR_PUBLIC;
	f->found.addr[0] = b;
	f->found.rssi = -60;
	f->found.connectable = true;
	if (name != NULL) {
		f->found.name_len = (uint8_t)strlen(name);
		memcpy(f->found.name, name, f->found.name_len);
	}
	return (f);
}

/* Started with the adapter; scans beside LE once set up. */
ATF_TC_WITHOUT_HEAD(classic_scan);
ATF_TC_BODY(classic_scan, tc)
{
	const struct daemon_event *e;
	uint8_t id[DAEMON_ID_SIZE];

	classic_hold = true;
	start();
	classic_hold = false;
	ATF_CHECK_EQ(1, fake.nclassic_new);
	ATF_CHECK(fake.classic_live);
	ev_done(fake.classic_start_req, 0);
	run();
	no_more();
	ATF_CHECK_EQ(0, daemon_scan(D, 10, true));
	ATF_CHECK(fake.scan_on);
	ATF_CHECK_EQ(1, fake.nclassic_scan);
	ATF_CHECK(fake.classic_scan_on);
	ev_done(fake.scan_req, 0);
	ev_done(fake.classic_scan_req, 0);
	run();
	check_reply(10, 0);		/* once: LE's end answers */
	no_more();
	fake_event(mk_classic(0x77, "UE BOOM 2"));
	run();
	if ((e = next(DAEMON_FOUND)) != NULL) {
		ATF_CHECK(e->device.classic);
		ATF_CHECK(e->device.has_class);
		ATF_CHECK_EQ(0x240404, e->device.class_of_device);
		ATF_CHECK_EQ(-60, e->device.rssi);
		ATF_CHECK_EQ(9, e->device.name_len);
		ATF_CHECK(!e->device.paired);
		memcpy(id, e->device.id, sizeof(id));
	}
	/* Its name, asked later, keeps the signal and the class. */
	now_ += 2;
	{
		struct engine_event *f = mk_classic(0x77, "UE BOOM 2!");

		f->found.has_class = false;
		f->found.rssi = 127;
		fake_event(f);
	}
	run();
	if ((e = next(DAEMON_FOUND)) != NULL) {
		ATF_CHECK_EQ(-60, e->device.rssi);
		ATF_CHECK_EQ(0x240404, e->device.class_of_device);
		ATF_CHECK_EQ(10, e->device.name_len);
	}
	/* Paired by the Classic engine, not LE's (G2b2a). */
	ATF_CHECK_EQ(0, daemon_pair(D, 11, id, true, true));
	ATF_CHECK_EQ(1, fake.nclassic_pair);
	ATF_CHECK_EQ(0x77, fake.classic_pair_addr[0]);
	ATF_CHECK_EQ(0, fake.npair);
	ev_done(fake.classic_pair_req, ENOTCONN);
	run();
	check_reply(11, ENOTCONN);
	/* Off: both engines. */
	ATF_CHECK_EQ(0, daemon_scan(D, 12, false));
	ATF_CHECK_EQ(2, fake.nclassic_scan);
	ATF_CHECK(!fake.classic_scan_on);
	ev_done(fake.classic_scan_req, 0);
	ev_done(fake.scan_req, 0);
	run();
	check_reply(12, 0);
	no_more();
	stop();
	ATF_CHECK(!fake.classic_live);
	ATF_CHECK_EQ(1, fake.nclassic_free);
}

/*
 * The same address advertising too: one device.  Found by inquiry, it
 * pairs over Classic, as headphones that advertise need (K540); LE when
 * asked for; and a transport it was not found by is refused.
 */
ATF_TC_WITHOUT_HEAD(classic_dual);
ATF_TC_BODY(classic_dual, tc)
{
	const struct daemon_event *e;
	struct engine_event *f;
	uint8_t id[DAEMON_ID_SIZE];

	classic_hold = true;
	start();
	classic_hold = false;
	ev_done(fake.classic_start_req, 0);
	ATF_CHECK_EQ(0, daemon_scan(D, 10, true));
	ev_done(fake.scan_req, 0);
	ev_done(fake.classic_scan_req, 0);
	fake_event(mk_classic(0x78, "Both"));
	run();
	check_reply(10, 0);
	ATF_REQUIRE((e = next(DAEMON_FOUND)) != NULL);
	memcpy(id, e->device.id, sizeof(id));
	now_ += 2;
	f = mk(ENGINE_FOUND, 0);
	f->found.addr_type = ENGINE_ADDR_PUBLIC;
	f->found.addr[0] = 0x78;
	fake_event(f);
	run();
	if ((e = next(DAEMON_FOUND)) != NULL) {
		ATF_CHECK(memcmp(e->device.id, id, sizeof(id)) == 0);
		ATF_CHECK(e->device.classic);
		ATF_CHECK(e->device.le);
	}
	ATF_CHECK_EQ(0, daemon_pair(D, 11, id, true, true));
	ATF_CHECK_EQ(1, fake.nclassic_pair);
	ATF_CHECK_EQ(0, fake.npair);
	ev_done(fake.classic_pair_req, ENOTCONN);
	run();
	check_reply(11, ENOTCONN);
	ATF_CHECK_EQ(0, daemon_pair_entering(D, 12, id, true, true, true,
	    DAEMON_T_LE));
	ATF_CHECK_EQ(1, fake.npair);
	ATF_CHECK_EQ(1, fake.nclassic_pair);
	stop();
}

/* pair with a transport the device was not found by: EPROTOTYPE. */
ATF_TC_WITHOUT_HEAD(pair_transport);
ATF_TC_BODY(pair_transport, tc)
{
	const struct daemon_event *e;
	struct engine_event *f;
	uint8_t cid[DAEMON_ID_SIZE], lid[DAEMON_ID_SIZE];

	classic_hold = true;
	start();
	classic_hold = false;
	ev_done(fake.classic_start_req, 0);
	ATF_CHECK_EQ(0, daemon_scan(D, 10, true));
	ev_done(fake.scan_req, 0);
	ev_done(fake.classic_scan_req, 0);
	fake_event(mk_classic(0x78, "Classic"));
	run();
	check_reply(10, 0);
	ATF_REQUIRE((e = next(DAEMON_FOUND)) != NULL);
	ATF_CHECK(e->device.classic);
	ATF_CHECK(!e->device.le);
	memcpy(cid, e->device.id, sizeof(cid));
	f = mk(ENGINE_FOUND, 0);
	f->found.addr_type = ENGINE_ADDR_PUBLIC;
	f->found.addr[0] = 0x79;
	fake_event(f);
	run();
	ATF_REQUIRE((e = next(DAEMON_FOUND)) != NULL);
	ATF_CHECK(!e->device.classic);
	ATF_CHECK(e->device.le);
	memcpy(lid, e->device.id, sizeof(lid));
	ATF_CHECK_EQ(0, daemon_pair_entering(D, 11, cid, true, true, true,
	    DAEMON_T_LE));
	run();
	check_reply(11, EPROTOTYPE);
	ATF_CHECK_EQ(0, daemon_pair_entering(D, 12, lid, true, true, true,
	    DAEMON_T_CLASSIC));
	run();
	check_reply(12, EPROTOTYPE);
	ATF_CHECK_EQ(0, fake.npair);
	ATF_CHECK_EQ(0, fake.nclassic_pair);
	/* The right one goes ahead. */
	ATF_CHECK_EQ(0, daemon_pair_entering(D, 13, cid, true, true, true,
	    DAEMON_T_CLASSIC));
	ATF_CHECK_EQ(1, fake.nclassic_pair);
	stop();
}

/* An adapter that refuses the set-up: LE scans alone. */
ATF_TC_WITHOUT_HEAD(classic_refused);
ATF_TC_BODY(classic_refused, tc)
{
	classic_hold = true;
	start();
	classic_hold = false;
	ev_done(fake.classic_start_req, EIO);
	run();
	ATF_CHECK_EQ(0, daemon_scan(D, 10, true));
	ATF_CHECK_EQ(0, fake.nclassic_scan);
	ev_done(fake.scan_req, 0);
	run();
	check_reply(10, 0);
	no_more();
	stop();
}

/* No Classic engine at all: the adapter is still used. */
ATF_TC_WITHOUT_HEAD(classic_none);
ATF_TC_BODY(classic_none, tc)
{
	classic_error = ENXIO;
	start();
	classic_error = 0;
	ATF_CHECK_EQ(1, fake.nclassic_new);
	ATF_CHECK(!fake.classic_live);
	ATF_CHECK(fake.live);
	ATF_CHECK_EQ(0, daemon_scan(D, 10, true));
	ATF_CHECK_EQ(0, fake.nclassic_scan);
	ev_done(fake.scan_req, 0);
	run();
	check_reply(10, 0);
	stop();
}

/* Classic-only records are kept, and never reach the LE engine. */
ATF_TC_WITHOUT_HEAD(classic_record);
ATF_TC_BODY(classic_record, tc)
{
	struct device_store_device a;
	struct daemon_device out[8];
	size_t n;

	mkrec(&a, 0xb1, false, true, "Speaker");
	a.transport = DEVICE_STORE_CLASSIC;
	a.addr_type = DEVICE_STORE_ADDR_PUBLIC;
	a.addr[5] = 0x00;
	a.link.have = 1;		/* a Classic key, not an LE one */
	memset(a.link.key, 0x5b, sizeof(a.link.key));
	preload(&a);
	start();
	n = daemon_devices(D, out, nitems(out));
	ATF_REQUIRE_EQ(1, n);
	ATF_CHECK(out[0].classic);
	ATF_CHECK_EQ(0, fake.nlist);
	stop();
}

/* Assigned Numbers 2.8.2: the kinds a Class of Device claims. */
ATF_TC_WITHOUT_HEAD(class_words);
ATF_TC_BODY(class_words, tc)
{
	ATF_CHECK_STREQ("headset", daemon_class_word(0x240404));
	ATF_CHECK_STREQ("headset", daemon_class_word(0x000408));
	ATF_CHECK_STREQ("speaker", daemon_class_word(0x240414));
	ATF_CHECK_STREQ("headphones", daemon_class_word(0x240418));
	ATF_CHECK_STREQ("audio", daemon_class_word(0x24043c));
	ATF_CHECK_STREQ("computer", daemon_class_word(0x00010c));
	ATF_CHECK_STREQ("phone", daemon_class_word(0x5a020c));
	ATF_CHECK_STREQ("keyboard", daemon_class_word(0x000540));
	ATF_CHECK_STREQ("mouse", daemon_class_word(0x000580));
	ATF_CHECK_STREQ("keyboard", daemon_class_word(0x0005c0));
	ATF_CHECK_STREQ("joystick", daemon_class_word(0x000504));
	ATF_CHECK_STREQ("gamepad", daemon_class_word(0x000508));
	ATF_CHECK_STREQ("tablet", daemon_class_word(0x000514));
	ATF_CHECK_STREQ("hid", daemon_class_word(0x000500));
	ATF_CHECK_STREQ("unknown", daemon_class_word(0x000000));
	ATF_CHECK_STREQ("unknown", daemon_class_word(0x001f00));
}

/* LE's reconnect list waits for the Classic set-up (G2b1, D155). */
ATF_TC_WITHOUT_HEAD(reconnect_after_classic);
ATF_TC_BODY(reconnect_after_classic, tc)
{
	struct device_store_device a;

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	classic_hold = true;
	start();
	classic_hold = false;
	ATF_CHECK_EQ(0, fake.nreconnect);
	ev_done(fake.classic_start_req, 0);
	run();
	ATF_CHECK_EQ(1, fake.nreconnect);
	ATF_CHECK_EQ(1, (int)fake.nlist);
	stop();
	/* A Classic set-up that fails lets it go too. */
	preload(&a);
	classic_hold = true;
	start();
	classic_hold = false;
	ATF_CHECK_EQ(0, fake.nreconnect);
	ev_done(fake.classic_start_req, EIO);
	run();
	ATF_CHECK_EQ(1, fake.nreconnect);
	stop();
	/* No Classic engine: at once, as before. */
	preload(&a);
	classic_error = ENXIO;
	start();
	classic_error = 0;
	ATF_CHECK_EQ(1, fake.nreconnect);
	stop();
}

/* --- Classic pairing (G2b2a, D157) --- */

/* The speaker found by inquiry, the Classic engine ready. */
static void
classic_found(uint8_t b, uint8_t *id)
{
	const struct daemon_event *e;

	classic_hold = true;
	start();
	classic_hold = false;
	ev_done(fake.classic_start_req, 0);
	run();
	no_more();
	fake_event(mk_classic(b, "UE BOOM 2"));
	run();
	ATF_REQUIRE((e = next(DAEMON_FOUND)) != NULL);
	memcpy(id, e->device.id, DAEMON_ID_SIZE);
}

static void
ev_link_key(uint32_t req, uint8_t fill, uint8_t type)
{
	struct engine_event *e = mk(ENGINE_KEYS, fake.classic_pair_dev);

	e->req = req;
	e->keys.has_link = true;
	memset(e->keys.link, fill, ENGINE_KEY_SIZE);
	e->keys.link_type = type;
	fake_event(e);
}

/* The reply to req among the events told, others passed over. */
static void
reply_among(uint32_t req, int error)
{
	while (iE < nE && E[iE].kind != DAEMON_REPLY)
		iE++;
	check_reply(req, error);
}

/* A Classic device paired: agreement, its link key, done. */
static void
classic_paired(uint32_t req, const uint8_t *id)
{
	struct engine_event *g;

	ATF_CHECK_EQ(0, daemon_pair(D, req, id, true, true));
	g = mk(ENGINE_NEEDS_AGREEMENT, fake.classic_pair_dev);
	g->req = fake.classic_pair_req;
	fake_event(g);
	run();
	ev_link_key(fake.classic_pair_req, 0x5a, 0x07);
	ev_done(fake.classic_pair_req, 0);
	run();
	check_reply(req, 0);
}

/*
 * Task G7b part 4c: a Classic peripheral connected once after pairing,
 * with nobody answered; connect, disconnect and forget go to the Classic
 * engine; its errors answered as LE's are (EISCONN ok, EACCES
 * "rejected", ENOENT "failed", ETIMEDOUT "unreachable").
 */
ATF_TC_WITHOUT_HEAD(classic_connect_wiring);
ATF_TC_BODY(classic_connect_wiring, tc)
{
	uint8_t id[DAEMON_ID_SIZE];
	uint32_t n;

	found_class = 0x002508;		/* Peripheral, gamepad (major 0x05) */
	classic_found(0x55, id);
	found_class = 0x240404;
	classic_paired(30, id);
	ATF_REQUIRE_EQ(1, fake.nclassic_connect);
	n = fake.classic_connect_dev;
	ATF_CHECK_EQ(fake.classic_pair_dev, n);
	ATF_CHECK_EQ(0x55, fake.classic_connect_addr[0]);
	ATF_CHECK_EQ(0, fake.nconnect);		/* not LE */
	ev_done(fake.classic_connect_req, ETIMEDOUT);
	run();
	iE = nE;			/* no reply: nobody asked */
	/* btctl connect */
	ATF_CHECK_EQ(0, daemon_connect(D, 40, id));
	ATF_REQUIRE_EQ(2, fake.nclassic_connect);
	ev_done(fake.classic_connect_req, EISCONN);
	run();
	reply_among(40, 0);
	iE = nE;
	ATF_CHECK_EQ(0, daemon_connect(D, 41, id));
	ev_done(fake.classic_connect_req, EACCES);
	run();
	reply_among(41, EAUTH);
	iE = nE;
	ATF_CHECK_EQ(0, daemon_connect(D, 42, id));
	ev_done(fake.classic_connect_req, ENOENT);
	run();
	reply_among(42, EOPNOTSUPP);
	iE = nE;
	ATF_CHECK_EQ(0, daemon_connect(D, 43, id));
	ev_done(fake.classic_connect_req, ETIMEDOUT);
	run();
	reply_among(43, ENOTCONN);
	iE = nE;
	ATF_CHECK_EQ(0, fake.nconnect);
	/* btctl disconnect */
	ATF_CHECK_EQ(0, daemon_disconnect(D, 44, id));
	run();
	reply_among(44, 0);
	ATF_REQUIRE_EQ(1, fake.nclassic_disconnect);
	ATF_CHECK_EQ(n, fake.classic_disconnect_dev);
	ev_done(fake.classic_disconnect_req, ENOTCONN);
	run();
	iE = nE;
	/* btctl forget: the record dropped, the link ended (G7d: unplugged) */
	ATF_CHECK_EQ(0, daemon_forget(D, 45, id));
	run();
	reply_among(45, 0);
	ATF_CHECK_EQ(1, fake.nclassic_disconnect);
	ATF_REQUIRE_EQ(1, fake.nclassic_unplug);
	ATF_CHECK_EQ(n, fake.classic_unplug_dev);
	ATF_REQUIRE(fake.nclassic_sdp_set > 0);
	ATF_CHECK_EQ(n, fake.classic_sdp_set_dev);
	ATF_CHECK_EQ(0, fake.classic_sdp_set_len);
	stop();
}

/*
 * Task G7d: a Classic device that sent VIRTUAL_CABLE_UNPLUG is forgotten
 * as btctl forget does (its file, record, key; clients told), without
 * an unplug or disconnect of ours; a second ENGINE_UNPLUGGED, or one for
 * a device being paired, changes nothing.
 */
ATF_TC_WITHOUT_HEAD(classic_unplugged);
ATF_TC_BODY(classic_unplugged, tc)
{
	const struct daemon_event *e;
	char name[DEVICE_STORE_NAME_SIZE];
	uint8_t id[DAEMON_ID_SIZE];
	uint32_t n;
	int sdp_sets;

	found_class = 0x002508;
	classic_found(0x55, id);
	found_class = 0x240404;
	classic_paired(30, id);
	n = fake.classic_connect_dev;
	ev_done(fake.classic_connect_req, 0);
	run();
	file_of(id, name);
	ATF_REQUIRE(faccessat(dirfd_, name, F_OK, 0) == 0);
	ATF_REQUIRE_EQ(1, (int)fake.classic_nkeys);
	sdp_sets = fake.nclassic_sdp_set;
	iE = nE;
	ev(ENGINE_CONNECTED, n);
	run();
	iE = nE;
	/* While pairing it again: kept */
	ATF_CHECK_EQ(0, daemon_pair(D, 31, id, true, true));
	ev(ENGINE_DISCONNECTED, n);
	ev(ENGINE_UNPLUGGED, n);
	run();
	ATF_CHECK(faccessat(dirfd_, name, F_OK, 0) == 0);
	ev_done(fake.classic_pair_req, ECANCELED);
	run();
	iE = nE;
	/* Unplugged: forgotten */
	ev(ENGINE_CONNECTED, n);
	run();
	iE = nE;
	ev(ENGINE_DISCONNECTED, n);
	ev(ENGINE_UNPLUGGED, n);
	run();
	while (iE < nE && !(E[iE].kind == DAEMON_DEVICE && E[iE].removed))
		iE++;
	if ((e = next(DAEMON_DEVICE)) != NULL) {
		ATF_CHECK(e->removed);
		ATF_CHECK(memcmp(e->device.id, id, sizeof(id)) == 0);
	}
	iE = nE;
	ATF_CHECK(faccessat(dirfd_, name, F_OK, 0) != 0);
	ATF_CHECK_EQ(0, (int)fake.classic_nkeys);
	ATF_CHECK_EQ(sdp_sets + 1, fake.nclassic_sdp_set);
	ATF_CHECK_EQ(n, fake.classic_sdp_set_dev);
	ATF_CHECK_EQ(0, fake.classic_sdp_set_len);
	ATF_CHECK_EQ(0, fake.nclassic_unplug);
	ATF_CHECK_EQ(0, fake.nclassic_disconnect);
	/* Again: nothing */
	ev(ENGINE_UNPLUGGED, n);
	run();
	no_more();
	ATF_CHECK_EQ(0, daemon_forget(D, 32, id));
	run();
	check_reply(32, ENOENT);
	stop();
}

/*
 * Task G7b part 4c: the saved records given to the Classic engine once
 * set up, with the device file's vendor numbers; read again while
 * connected, the input device made anew only if its descriptor changed.
 */
ATF_TC_WITHOUT_HEAD(classic_sdp_given);
ATF_TC_BODY(classic_sdp_given, tc)
{
	static uint8_t map[40], buf[SDP_SAVED_MAX];
	struct device_store_device a;
	struct sdp_hid h;
	size_t len, i;
	int fd;

	for (i = 0; i + 2 <= sizeof(map); i += 2) {
		map[i] = 0x05;
		map[i + 1] = 0x01;
	}
	memset(&h, 0, sizeof(h));
	h.control_psm = 0x0011;
	h.interrupt_psm = 0x0013;
	h.virtual_cable = h.reconnect_initiate = h.battery_power = -1;
	h.normally_connectable = h.boot_device = -1;
	h.descriptor = map;
	h.descriptor_len = sizeof(map);
	len = sdp_hid_save(&h, buf, sizeof(buf));
	ATF_REQUIRE(len > 0);
	mkrec(&a, 0xd1, false, false, "DualSense");
	a.transport = DEVICE_STORE_CLASSIC;
	a.addr_type = DEVICE_STORE_ADDR_PUBLIC;
	a.addr[5] = 0x00;
	a.link.have = 1;
	memset(a.link.key, 0x5a, sizeof(a.link.key));
	a.have_hid = 1;
	a.hid_vendor = 0x054c;
	a.hid_product = 0x0ce6;
	a.hid_version = 0x0100;
	preload(&a);
	ATF_REQUIRE((fd = open(DIR_NAME, O_RDONLY | O_DIRECTORY)) >= 0);
	ATF_REQUIRE_EQ(0, device_store_sdp_save(fd, a.id, buf, len));
	close(fd);
	start();
	ATF_REQUIRE_EQ(1, fake.nclassic_sdp_set);
	ATF_CHECK_EQ(1, fake.classic_sdp_set_dev);
	/* With its address, for it to connect to us (G7c) */
	ATF_CHECK(memcmp(fake.classic_sdp_set_addr, a.addr, 6) == 0);
	ATF_CHECK_EQ(len, fake.classic_sdp_set_len);
	ATF_CHECK(fake.classic_sdp_set_pnp.present);
	ATF_CHECK_EQ(2, fake.classic_sdp_set_pnp.source);
	ATF_CHECK_EQ(0x054c, fake.classic_sdp_set_pnp.vendor);
	ATF_CHECK_EQ(0x0ce6, fake.classic_sdp_set_pnp.product);
	/* Connected from it */
	memcpy(fake.classic_sdp, buf, len);
	fake.classic_sdp_len = len;
	fake.classic_pnp = fake.classic_sdp_set_pnp;
	ev(ENGINE_CONNECTED, 1);
	run();
	ATF_REQUIRE_EQ(1, ncreate);
	fb_record(&FB[0], BTHID_OP_READY, 0, 0, NULL, 0);
	run();
	/* Read again, the same: the input device kept */
	ev(ENGINE_SDP, 1);
	run();
	ATF_CHECK_EQ(1, ncreate);
	/* Read again, changed: made anew */
	map[0] = 0x06;
	len = sdp_hid_save(&h, buf, sizeof(buf));
	memcpy(fake.classic_sdp, buf, len);
	fake.classic_sdp_len = len;
	ev(ENGINE_SDP, 1);
	run();
	ATF_CHECK_EQ(2, ncreate);
	stop();
}

/* Agreement, the link key saved, given to the engine; paired. */
ATF_TC_WITHOUT_HEAD(classic_pair_saved);
ATF_TC_BODY(classic_pair_saved, tc)
{
	struct device_store_device r;
	struct engine_event *g;
	const struct daemon_event *e;
	uint8_t id[DAEMON_ID_SIZE];

	classic_found(0x77, id);
	ATF_CHECK_EQ(1, fake.nclassic_keys);	/* at the start: none */
	ATF_CHECK_EQ(0, (int)fake.classic_nkeys);
	ATF_CHECK_EQ(0, daemon_pair(D, 30, id, true, true));
	ATF_CHECK_EQ(1, fake.nclassic_pair);
	g = mk(ENGINE_NEEDS_AGREEMENT, fake.classic_pair_dev);
	g->req = fake.classic_pair_req;
	fake_event(g);
	run();
	ATF_CHECK_EQ(1, fake.nclassic_answer);
	ATF_CHECK(fake.classic_answer_yes);
	ATF_CHECK_EQ(0, fake.nanswer);		/* not LE's */
	ev_link_key(fake.classic_pair_req, 0x5a, 0x07);
	ev_done(fake.classic_pair_req, 0);
	run();
	check_reply(30, 0);
	read_rec(id, &r);
	ATF_CHECK_EQ(DEVICE_STORE_CLASSIC, r.transport);
	ATF_CHECK_EQ(DEVICE_STORE_ADDR_PUBLIC, r.addr_type);
	ATF_CHECK_EQ(0x77, r.addr[0]);
	ATF_CHECK(r.link.have);
	ATF_CHECK_EQ(0x5a, r.link.key[0]);
	ATF_CHECK_EQ(0x5a, r.link.key[15]);
	ATF_CHECK(!r.link.authenticated);	/* 0x07: unauthenticated */
	ATF_CHECK(r.link.sc);			/* from P-256 */
	ATF_CHECK(!r.ltk.have);
	ATF_CHECK_STREQ("headset", r.kind);
	ATF_CHECK_EQ(0, fake.nclassic_connect);	/* not a peripheral */
	/* Given to the engine for its Link Key Requests. */
	ATF_CHECK_EQ(2, fake.nclassic_keys);
	ATF_CHECK_EQ(1, (int)fake.classic_nkeys);
	ATF_CHECK_EQ(0x77, fake.classic_key_addr[0]);
	ATF_CHECK_EQ(0x5a, fake.classic_key[0]);
	ATF_CHECK_EQ(0, (int)fake.nlist);	/* not on LE's list */
	ATF_REQUIRE((e = next(DAEMON_DEVICE)) != NULL);
	ATF_CHECK(e->device.paired);
	ATF_CHECK(e->device.classic);
	stop();
	/* After a restart: still paired, its key given again. */
	classic_hold = true;
	start();
	classic_hold = false;
	ev_done(fake.classic_start_req, 0);
	run();
	ATF_CHECK_EQ(1, (int)fake.classic_nkeys);
	ATF_CHECK_EQ(0x5a, fake.classic_key[0]);
	stop();
}

/* Without agreement: no, and needs-confirmation; nothing saved. */
ATF_TC_WITHOUT_HEAD(classic_pair_agreement);
ATF_TC_BODY(classic_pair_agreement, tc)
{
	struct engine_event *g;
	char name[DEVICE_STORE_NAME_SIZE];
	uint8_t id[DAEMON_ID_SIZE];

	classic_found(0x78, id);
	ATF_CHECK_EQ(0, daemon_pair(D, 31, id, true, false));
	g = mk(ENGINE_NEEDS_AGREEMENT, fake.classic_pair_dev);
	g->req = fake.classic_pair_req;
	fake_event(g);
	run();
	ATF_CHECK_EQ(1, fake.nclassic_answer);
	ATF_CHECK(!fake.classic_answer_yes);
	ev_done(fake.classic_pair_req, EPERM);
	run();
	check_reply(31, ENEEDAUTH);
	file_of(id, name);
	ATF_CHECK(faccessat(dirfd_, name, F_OK, 0) != 0);
	/* A done with no key is no pairing. */
	ATF_CHECK_EQ(0, daemon_pair(D, 32, id, true, true));
	ev_done(fake.classic_pair_req, 0);
	run();
	check_reply(32, EPROTO);
	/* Not set up: refused. */
	stop();
	classic_hold = true;
	start();
	classic_hold = false;
	ev_done(fake.classic_start_req, EIO);
	run();
	fake_event(mk_classic(0x78, "UE BOOM 2"));
	run();
	{
		const struct daemon_event *e;

		/* An unknown device's ID is new each start. */
		ATF_REQUIRE((e = next(DAEMON_FOUND)) != NULL);
		memcpy(id, e->device.id, DAEMON_ID_SIZE);
	}
	ATF_CHECK_EQ(0, daemon_pair(D, 33, id, true, true));
	run();
	check_reply(33, ENOTSUP);
	stop();
}

/* Cancel goes to the Classic engine; forget takes its key back. */
ATF_TC_WITHOUT_HEAD(classic_pair_cancel_forget);
ATF_TC_BODY(classic_pair_cancel_forget, tc)
{
	uint8_t id[DAEMON_ID_SIZE];

	classic_found(0x79, id);
	ATF_CHECK_EQ(0, daemon_pair(D, 34, id, true, true));
	ATF_CHECK_EQ(0, daemon_cancel(D, 34));
	ATF_CHECK_EQ(1, fake.nclassic_cancel);
	ATF_CHECK_EQ(0, fake.ncancel);		/* not LE's */
	ev_done(fake.classic_pair_req, ECANCELED);
	run();
	check_reply(34, ECANCELED);
	ATF_CHECK_EQ(0, daemon_pair(D, 35, id, true, true));
	ev_link_key(fake.classic_pair_req, 0x11, 0x04);
	ev_done(fake.classic_pair_req, 0);
	run();
	check_reply(35, 0);
	ATF_CHECK(next(DAEMON_DEVICE) != NULL);		/* paired */
	ATF_CHECK_EQ(1, (int)fake.classic_nkeys);
	ATF_CHECK_EQ(0, daemon_forget(D, 36, id));
	run();
	ATF_CHECK(next(DAEMON_DEVICE) != NULL);		/* removed */
	check_reply(36, 0);
	ATF_CHECK_EQ(0, (int)fake.classic_nkeys);
	stop();
}

/* G2b2b: an enter-pin question passed on, and the answer back. */
ATF_TC_WITHOUT_HEAD(classic_pin);
ATF_TC_BODY(classic_pin, tc)
{
	struct engine_event *q;
	const struct daemon_event *e;
	uint8_t id[DAEMON_ID_SIZE];

	classic_found(0x78, id);
	ATF_CHECK_EQ(0, daemon_pair_entering(D, 41, id, true, true, false,
	    DAEMON_T_ANY));
	ATF_CHECK_EQ(ENOENT, daemon_pin(D, 40, "0000", 4));
	q = mk(ENGINE_QUESTION, fake.classic_pair_dev);
	q->req = fake.classic_pair_req;
	q->question = ENGINE_Q_ENTER_PIN;
	q->seconds = 25;
	fake_event(q);
	run();
	if ((e = next(DAEMON_QUESTION)) != NULL) {
		ATF_CHECK_EQ(41, e->req);
		ATF_CHECK_EQ(ENGINE_Q_ENTER_PIN, e->question);
		ATF_CHECK_EQ(25, e->seconds);
	}
	ATF_CHECK_EQ(0, daemon_pin(D, 41, "1234", 4));
	ATF_CHECK_EQ(1, fake.nclassic_pin);
	ATF_CHECK_STREQ("1234", fake.classic_pin);
	ev_done(fake.classic_pair_req, EPERM);
	run();
	check_reply(41, EPERM);
	/* A client that cannot give one: refused at once, no question. */
	ATF_CHECK_EQ(0, daemon_pair_entering(D, 42, id, true, false, true,
	    DAEMON_T_ANY));
	q = mk(ENGINE_QUESTION, fake.classic_pair_dev);
	q->req = fake.classic_pair_req;
	q->question = ENGINE_Q_ENTER_PIN;
	q->seconds = 25;
	fake_event(q);
	run();
	ATF_CHECK_EQ(2, fake.nclassic_pin);
	ATF_CHECK_STREQ("", fake.classic_pin);
	no_more();				/* no question */
	stop();
}

/*
 * G2b2c: can_show given to the engine; a compare question passed on
 * with its number, and the answer back.
 */
ATF_TC_WITHOUT_HEAD(classic_compare);
ATF_TC_BODY(classic_compare, tc)
{
	struct engine_event *q;
	const struct daemon_event *e;
	uint8_t id[DAEMON_ID_SIZE];

	classic_found(0x78, id);
	ATF_CHECK_EQ(0, daemon_pair_entering(D, 41, id, true, false, false,
	    DAEMON_T_ANY));
	ATF_CHECK(fake.classic_pair_can_show);
	ATF_CHECK_EQ(ENOENT, daemon_compare(D, 40, true));
	q = mk(ENGINE_QUESTION, fake.classic_pair_dev);
	q->req = fake.classic_pair_req;
	q->question = ENGINE_Q_COMPARE;
	q->code = 42917;
	q->seconds = 25;
	fake_event(q);
	run();
	if ((e = next(DAEMON_QUESTION)) != NULL) {
		ATF_CHECK_EQ(41, e->req);
		ATF_CHECK_EQ(ENGINE_Q_COMPARE, e->question);
		ATF_CHECK_EQ(42917, e->code);
		ATF_CHECK_EQ(25, e->seconds);
	}
	no_more();
	ATF_CHECK_EQ(0, fake.nclassic_answer);	/* not answered for it */
	ATF_CHECK_EQ(0, daemon_compare(D, 41, false));
	ATF_CHECK_EQ(1, fake.nclassic_answer);
	ATF_CHECK(!fake.classic_answer_yes);
	ev_done(fake.classic_pair_req, EPERM);
	run();
	check_reply(41, EPERM);
	ATF_CHECK_EQ(ENOENT, daemon_compare(D, 41, true));	/* over */
	/* A client that cannot show one: said to the engine. */
	ATF_CHECK_EQ(0, daemon_pair_entering(D, 42, id, false, false, true,
	    DAEMON_T_ANY));
	ATF_CHECK(!fake.classic_pair_can_show);
	ev_done(fake.classic_pair_req, EAUTH);
	run();
	check_reply(42, EAUTH);
	stop();
}

/*
 * G14: a window for a pairing the device starts; the device added once
 * it does, its question passed on though its events carry dev 0, its
 * key saved; ETIMEDOUT if none came; one pairing at a time.
 */
ATF_TC_WITHOUT_HEAD(classic_incoming);
ATF_TC_BODY(classic_incoming, tc)
{
	struct daemon_device v[8];
	struct engine_event *g;
	const struct daemon_event *e;
	size_t i, n;
	bool seen;

	classic_hold = true;
	start();
	classic_hold = false;
	ev_done(fake.classic_start_req, 0);
	run();
	no_more();
	ATF_CHECK_EQ(EINVAL, daemon_pair_incoming(D, 40, 30, true));
	ATF_CHECK_EQ(EINVAL, daemon_pair_incoming(D, 40, 61, true));
	ATF_CHECK_EQ(0, fake.nclassic_incoming);
	ATF_CHECK_EQ(0, daemon_pair_incoming(D, 41, 60, true));
	ATF_CHECK_EQ(1, fake.nclassic_incoming);
	ATF_CHECK_EQ(60, fake.classic_incoming_seconds);
	ATF_CHECK(fake.classic_pair_can_show);
	ATF_CHECK_EQ(0, daemon_pair_incoming(D, 42, 60, true));
	run();
	check_reply(42, EBUSY);
	/* The device starts, gives its name, and asks. */
	g = mk(ENGINE_PAIR_FROM, 0);
	g->req = fake.classic_pair_req;
	g->found.classic = true;
	memset(g->found.addr, 0x61, ENGINE_ADDR_SIZE);
	g->found.rssi = 127;
	g->found.has_class = true;	/* from its Connection Request */
	g->found.class_of_device = 0x5a020c;
	fake_event(g);
	g = mk(ENGINE_FOUND, 0);
	g->found.classic = true;
	memset(g->found.addr, 0x61, ENGINE_ADDR_SIZE);
	g->found.rssi = 127;
	g->found.name_len = 5;
	memcpy(g->found.name, "Phone", 5);
	fake_event(g);
	g = mk(ENGINE_QUESTION, 0);
	g->req = fake.classic_pair_req;
	g->question = ENGINE_Q_INCOMING;
	g->seconds = 25;
	fake_event(g);
	run();
	while (iE < nE && E[iE].kind == DAEMON_FOUND)
		iE++;
	if ((e = next(DAEMON_QUESTION)) != NULL) {
		ATF_CHECK_EQ(41, e->req);
		ATF_CHECK_EQ(ENGINE_Q_INCOMING, e->question);
		ATF_CHECK_EQ(5, e->device.name_len);
		ATF_CHECK(memcmp(e->device.name, "Phone", 5) == 0);
		ATF_CHECK_EQ(0x61, e->device.addr[0]);
	}
	no_more();
	ATF_CHECK_EQ(0, daemon_compare(D, 41, true));
	ATF_CHECK_EQ(1, fake.nclassic_answer);
	ATF_CHECK(fake.classic_answer_yes);
	ev_link_key(fake.classic_pair_req, 0x5a, 0x08);
	ev_done(fake.classic_pair_req, 0);
	run();
	reply_among(41, 0);
	n = daemon_devices(D, v, nitems(v));
	seen = false;
	for (i = 0; i < n; i++)
		if (v[i].paired && v[i].addr[0] == 0x61) {
			seen = true;
			ATF_CHECK(v[i].classic);
			ATF_CHECK_EQ(5, v[i].name_len);
			ATF_CHECK_STREQ("phone", v[i].kind);
		}
	ATF_CHECK_MSG(seen, "the device not saved");
	/* Nobody in the window. */
	iE = nE;
	ATF_CHECK_EQ(0, daemon_pair_incoming(D, 43, 31, false));
	ATF_CHECK(!fake.classic_pair_can_show);
	ev_done(fake.classic_pair_req, ETIMEDOUT);
	run();
	reply_among(43, ETIMEDOUT);
	stop();
}

/* G2b2b: the SSP setting saved, kept with the name, and given. */
ATF_TC_WITHOUT_HEAD(adapter_ssp);
ATF_TC_BODY(adapter_ssp, tc)
{
	struct daemon_adapter ad;
	char buf[256];

	start();
	ATF_CHECK_EQ(1, fake.classic_ssp);	/* on unless said */
	ATF_CHECK_EQ(0, daemon_adapter_ssp(D, 10, false));
	run();
	(void)next(DAEMON_ADAPTER);
	check_reply(10, 0);
	get_file("adapter", buf, sizeof(buf));
	ATF_CHECK_STREQ("bluetooth-adapter 1\nssp off\nend\n", buf);
	ATF_REQUIRE(daemon_adapter(D, &ad));
	ATF_CHECK(ad.ssp_off);
	ATF_CHECK_EQ(0, daemon_adapter_set(D, 11, (const uint8_t *)"Desk",
	    4, -1));
	run();
	(void)next(DAEMON_ADAPTER);
	check_reply(11, 0);
	get_file("adapter", buf, sizeof(buf));
	ATF_CHECK_STREQ("bluetooth-adapter 1\nname Desk\nssp off\nend\n",
	    buf);
	discard = true;
	run();
	stop();
	start();
	ATF_CHECK_EQ(0, fake.classic_ssp);	/* read back, given */
	ATF_CHECK_EQ(0, daemon_adapter_ssp(D, 12, true));
	run();
	(void)next(DAEMON_ADAPTER);
	check_reply(12, 0);
	get_file("adapter", buf, sizeof(buf));
	ATF_CHECK_STREQ("bluetooth-adapter 0\nname Desk\nend\n", buf);
	discard = true;
	run();
	stop();
}

/* Task F6a: the battery level, while connected, told on change. */
ATF_TC_WITHOUT_HEAD(battery);
ATF_TC_BODY(battery, tc)
{
	struct device_store_device a;
	const struct daemon_event *e;
	struct engine_event *g;
	uint32_t n;

	mkrec(&a, 0xa1, true, true, "Mouse");
	preload(&a);
	start();
	/* Before the link: nothing */
	n = num_of(0xa1);
	g = mk(ENGINE_BATTERY, n);
	g->code = 50;
	fake_event(g);
	run();
	no_more();
	n = mouse_ready(0xa1);
	g = mk(ENGINE_BATTERY, n);
	g->code = 85;
	fake_event(g);
	run();
	if ((e = next(DAEMON_DEVICE)) != NULL) {
		ATF_CHECK(e->device.connected);
		ATF_CHECK_EQ(85, e->device.battery);
	}
	/* The same again: not told; over 100: ignored */
	fake_event(g);
	g = mk(ENGINE_BATTERY, n);
	g->code = 101;
	fake_event(g);
	run();
	no_more();
	g = mk(ENGINE_BATTERY, n);
	g->code = 0;
	fake_event(g);
	run();
	if ((e = next(DAEMON_DEVICE)) != NULL)
		ATF_CHECK_EQ(0, e->device.battery);
	/* Gone with the link, and not saved */
	ev(ENGINE_DISCONNECTED, n);
	run();
	if ((e = next(DAEMON_DEVICE)) != NULL) {
		ATF_CHECK(!e->device.connected);
		ATF_CHECK_EQ(-1, e->device.battery);
	}
	stop();
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, battery);
	ATF_TP_ADD_TC(tp, classic_pin);
	ATF_TP_ADD_TC(tp, classic_compare);
	ATF_TP_ADD_TC(tp, classic_incoming);
	ATF_TP_ADD_TC(tp, adapter_ssp);
	ATF_TP_ADD_TC(tp, classic_pair_saved);
	ATF_TP_ADD_TC(tp, classic_pair_agreement);
	ATF_TP_ADD_TC(tp, classic_pair_cancel_forget);
	ATF_TP_ADD_TC(tp, reconnect_after_classic);
	ATF_TP_ADD_TC(tp, classic_scan);
	ATF_TP_ADD_TC(tp, classic_dual);
	ATF_TP_ADD_TC(tp, pair_transport);
	ATF_TP_ADD_TC(tp, classic_refused);
	ATF_TP_ADD_TC(tp, classic_none);
	ATF_TP_ADD_TC(tp, classic_record);
	ATF_TP_ADD_TC(tp, class_words);
	ATF_TP_ADD_TC(tp, starting);
	ATF_TP_ADD_TC(tp, scanning);
	ATF_TP_ADD_TC(tp, pairing);
	ATF_TP_ADD_TC(tp, reconnect_default);
	ATF_TP_ADD_TC(tp, pairing_identity);
	ATF_TP_ADD_TC(tp, found_kept_while_pairing);
	ATF_TP_ADD_TC(tp, needs_confirmation);
	ATF_TP_ADD_TC(tp, pairing_not_saved);
	ATF_TP_ADD_TC(tp, pairing_requests);
	ATF_TP_ADD_TC(tp, key_refused);
	ATF_TP_ADD_TC(tp, key_refused_classic);
	ATF_TP_ADD_TC(tp, forgetting);
	ATF_TP_ADD_TC(tp, hid_mouse);
	ATF_TP_ADD_TC(tp, hid_report_lengths);
	ATF_TP_ADD_TC(tp, hid_sleep);
	ATF_TP_ADD_TC(tp, hid_release);
	ATF_TP_ADD_TC(tp, hid_release_refused);
	ATF_TP_ADD_TC(tp, hid_abilities);
	ATF_TP_ADD_TC(tp, pair_kind);
	ATF_TP_ADD_TC(tp, gatt_cache);
	ATF_TP_ADD_TC(tp, classic_sdp);
	ATF_TP_ADD_TC(tp, classic_hid);
	ATF_TP_ADD_TC(tp, classic_connect_wiring);
	ATF_TP_ADD_TC(tp, classic_unplugged);
	ATF_TP_ADD_TC(tp, classic_sdp_given);
	ATF_TP_ADD_TC(tp, irk_passed);
	ATF_TP_ADD_TC(tp, ready_time);
	ATF_TP_ADD_TC(tp, adapter_waits);
	ATF_TP_ADD_TC(tp, adapter_gone);
	ATF_TP_ADD_TC(tp, adapter_rebuilt);
	ATF_TP_ADD_TC(tp, adapter_reset);
	ATF_TP_ADD_TC(tp, import_hcsecd);
	ATF_TP_ADD_TC(tp, import_hcsecd_fails);
	ATF_TP_ADD_TC(tp, hid_kernel);
	ATF_TP_ADD_TC(tp, hid_services);
	ATF_TP_ADD_TC(tp, hid_refused);
	ATF_TP_ADD_TC(tp, hid_names);
	ATF_TP_ADD_TC(tp, any_order);
	ATF_TP_ADD_TC(tp, conf_name);
	ATF_TP_ADD_TC(tp, connecting);
	ATF_TP_ADD_TC(tp, gatt_found);
	ATF_TP_ADD_TC(tp, gatt_watch);
	ATF_TP_ADD_TC(tp, gatt_changed);
	ATF_TP_ADD_TC(tp, gatt_write_adapter_gone);
	ATF_TP_ADD_TC(tp, new_fails_early);
	ATF_TP_ADD_TC(tp, disconnecting);
	ATF_TP_ADD_TC(tp, device_settings);
	ATF_TP_ADD_TC(tp, adapter_name);
	ATF_TP_ADD_TC(tp, adapter_off);
	ATF_TP_ADD_TC(tp, refreshing);
	return (atf_no_error());
}
