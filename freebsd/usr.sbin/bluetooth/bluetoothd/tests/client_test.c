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
 * Tests of client.c (task C7): the tests of docs/client.md section 10
 * that need no adapter.  The real daemon runs with fake_le.c's engine;
 * test clients connect to a socket in the test's own directory, and the
 * user each one has is set by the test.
 */

#include <sys/param.h>
#include <sys/nv.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/ucred.h>
#include <sys/un.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "client.h"
#include "clock.h"
#include "daemon.h"
#include "device_store.h"
#include "fake_le.h"

#define	SOCK	"s.sock"
#define	DIR_NAME "001122aabbcc"
#define	GROUP	28		/* the group bluetooth, in these tests */

static struct clients	*C;
static struct daemon	*D;
static int		 lfd = -1, storefd = -1;
static uid_t		 next_uid;
static gid_t		 next_groups[XU_NGROUPS];
static int		 next_ngroups;
static gid_t		 setup_gid = GROUP;	/* for clients_new() */
static time_t		 now_;

/* As LOCAL_PEERCRED: the effective group first, at most XU_NGROUPS. */
static int
fake_cred(int fd, struct xucred *xu)
{
	(void)fd;
	memset(xu, 0, sizeof(*xu));
	xu->cr_version = XUCRED_VERSION;
	xu->cr_uid = next_uid;
	xu->cr_ngroups = next_ngroups;
	memcpy(xu->cr_groups, next_groups, sizeof(gid_t) * next_ngroups);
	return (0);
}

static time_t
fclock(void)
{
	return (now_);
}

static void
turn(void)
{
	int i;

	for (i = 0; i < 8; i++) {
		clients_run(C);
		daemon_run(D);
	}
}

static void
mkrec(struct device_store_device *r, uint8_t b, const char *name)
{
	memset(r, 0, sizeof(*r));
	memset(r->id, b, sizeof(r->id));
	r->addr[0] = b;
	r->addr[5] = 0xc0;
	r->addr_type = DEVICE_STORE_ADDR_RANDOM_STATIC;
	r->transport = DEVICE_STORE_LE;
	r->reconnect = 1;
	r->name_len = strlen(name);
	memcpy(r->name, name, r->name_len);
	r->ltk.have = 1;
	memset(r->ltk.key, b, sizeof(r->ltk.key));
	r->ltk.size = 16;
	r->ltk.sc = 1;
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

/* No hcsecd files (task G12). */
static int
no_hcsecd(void **conf, size_t *clen, void **keys, size_t *klen)
{
	*conf = *keys = NULL;
	*clen = *klen = 0;
	return (0);
}

static void
setup(void)
{
	struct sockaddr_un sun;

	fake_reset();
	daemon_hcsecd_read_fn = no_hcsecd;
	now_ = 100;
	clock_s_fn = fclock;
	client_peer_cred = fake_cred;
	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_UNIX;
	strlcpy(sun.sun_path, SOCK, sizeof(sun.sun_path));
	ATF_REQUIRE((lfd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK,
	    0)) >= 0);
	ATF_REQUIRE_EQ(0, bind(lfd, (struct sockaddr *)&sun, sizeof(sun)));
	ATF_REQUIRE_EQ(0, listen(lfd, 16));
	ATF_REQUIRE((C = clients_new(lfd, setup_gid)) != NULL);
	ATF_REQUIRE((storefd = open(".", O_RDONLY | O_DIRECTORY)) >= 0);
	ATF_REQUIRE((D = daemon_new("ubt0", storefd, NULL, clients_event,
	    C)) != NULL);
	clients_attach(C, D);
	{
		struct engine_event e;

		memset(&e, 0, sizeof(e));
		e.kind = ENGINE_DONE;
		e.req = fake.start_req;
		fake_event(&e);
	}
	turn();
}

static void
teardown(void)
{
	clients_free(C);
	daemon_free(D);
	close(lfd);
	close(storefd);
	unlink(SOCK);
}

/* A client with this user and these groups, connected and accepted. */
static int
conn_groups(uid_t uid, const gid_t *groups, int n)
{
	struct sockaddr_un sun;
	int fd;

	next_uid = uid;
	next_ngroups = n;
	memcpy(next_groups, groups, sizeof(gid_t) * n);
	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_UNIX;
	strlcpy(sun.sun_path, SOCK, sizeof(sun.sun_path));
	ATF_REQUIRE((fd = socket(AF_UNIX, SOCK_SEQPACKET, 0)) >= 0);
	ATF_REQUIRE_EQ(0, connect(fd, (struct sockaddr *)&sun, sizeof(sun)));
	turn();
	return (fd);
}

/* A client with this user, its own group only. */
static int
conn(uid_t uid)
{
	gid_t g = (gid_t)uid;

	return (conn_groups(uid, &g, 1));
}

static void
put(int fd, nvlist_t *nvl)
{
	size_t len;
	void *buf;

	ATF_REQUIRE((buf = nvlist_pack(nvl, &len)) != NULL);
	nvlist_destroy(nvl);
	ATF_REQUIRE_EQ((ssize_t)len, send(fd, buf, len, MSG_EOR));
	free(buf);
}

/* The next whole message, or NULL if none is there. */
static nvlist_t *
get(int fd)
{
	static uint8_t buf[CLIENT_OUT_MAX + 1];
	struct msghdr mh;
	struct iovec iov;
	size_t len;
	ssize_t n;
	int tries;

	for (len = 0, tries = 0;;) {
		memset(&mh, 0, sizeof(mh));
		iov.iov_base = buf + len;
		iov.iov_len = sizeof(buf) - len;
		mh.msg_iov = &iov;
		mh.msg_iovlen = 1;
		if ((n = recvmsg(fd, &mh, MSG_DONTWAIT)) < 0) {
			ATF_REQUIRE_EQ(EAGAIN, errno);
			if (len == 0)
				return (NULL);
			/* The rest is still being sent. */
			ATF_REQUIRE(++tries < 1000);
			turn();
			continue;
		}
		if (n == 0)
			return (NULL);
		len += (size_t)n;
		if (mh.msg_flags & MSG_EOR)
			break;
	}
	return (nvlist_unpack(buf, len, 0));
}

static nvlist_t *
req(uint64_t id, const char *op)
{
	nvlist_t *nvl = nvlist_create(0);

	nvlist_add_number(nvl, "id", id);
	nvlist_add_string(nvl, "op", op);
	return (nvl);
}

/* The next message is the reply to id with this error word. */
static nvlist_t *
expect(int fd, uint64_t id, const char *word)
{
	nvlist_t *m;

	turn();
	if ((m = get(fd)) == NULL) {
		ATF_CHECK_MSG(false, "no reply to %ju", (uintmax_t)id);
		return (NULL);
	}
	ATF_CHECK_MSG(nvlist_exists_number(m, "id") &&
	    nvlist_get_number(m, "id") == id, "reply to %ju",
	    (uintmax_t)id);
	ATF_CHECK_MSG(nvlist_exists_string(m, "error") &&
	    strcmp(nvlist_get_string(m, "error"), word) == 0,
	    "%ju: %s, not %s", (uintmax_t)id,
	    nvlist_exists_string(m, "error") ?
	    nvlist_get_string(m, "error") : "(none)", word);
	return (m);
}

static void
expect_done(int fd, uint64_t id, const char *word)
{
	nvlist_t *m;

	if ((m = expect(fd, id, word)) != NULL)
		nvlist_destroy(m);
}

static void
hello(int fd)
{
	nvlist_t *r = req(1, "hello");

	nvlist_add_number(r, "version", CLIENT_VERSION);
	put(fd, r);
	expect_done(fd, 1, "ok");
}

static void
nothing(int fd)
{
	nvlist_t *m;

	turn();
	if ((m = get(fd)) != NULL) {
		ATF_CHECK_MSG(false, "an unexpected message");
		nvlist_destroy(m);
	}
}

static void
ev_done(uint32_t r, int error)
{
	struct engine_event e;

	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_DONE;
	e.req = r;
	e.error = error;
	fake_event(&e);
}

static void
ev_found(uint8_t b, const void *name, size_t len, uint16_t appearance)
{
	struct engine_event e;

	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_FOUND;
	e.found.addr_type = ENGINE_ADDR_RANDOM;
	e.found.addr[0] = b;
	e.found.addr[5] = 0xc0;
	e.found.rssi = -50;
	e.found.name_len = (uint8_t)len;
	memcpy(e.found.name, name, len);
	if (appearance != 0) {
		e.found.has_appearance = true;
		e.found.appearance = appearance;
	}
	fake_event(&e);
}

/* Test 3: every request at both levels; and the common rules. */
ATF_TC_WITHOUT_HEAD(levels);
ATF_TC_BODY(levels, tc)
{
	static const char *control[] = { "scan", "pair", "answer", "forget",
	    "cancel", "connect", "disconnect", "device-set", "adapter-set",
	    "refresh", "gatt-list", "gatt-read" };
	nvlist_t *r, *m;
	size_t i;
	int v, a;

	setup();
	v = conn(1001);
	/* Nothing before hello; then the level is said. */
	r = req(2, "devices");
	put(v, r);
	expect_done(v, 2, "bad-request");
	r = req(1, "hello");
	nvlist_add_number(r, "version", 7);
	put(v, r);
	if ((m = expect(v, 1, "version")) != NULL) {
		ATF_CHECK_EQ(CLIENT_VERSION, nvlist_get_number(m, "version"));
		nvlist_destroy(m);
	}
	r = req(1, "hello");
	nvlist_add_number(r, "version", CLIENT_VERSION);
	put(v, r);
	if ((m = expect(v, 1, "ok")) != NULL) {
		ATF_CHECK_STREQ("view", nvlist_get_string(m, "level"));
		ATF_CHECK(nvlist_exists_string_array(m, "features"));
		nvlist_destroy(m);
	}
	put(v, req(3, "devices"));
	expect_done(v, 3, "ok");
	r = req(4, "watch");
	nvlist_add_bool(r, "on", true);
	put(v, r);
	expect_done(v, 4, "ok");
	/* Control requests, with every key they need: refused to View. */
	for (i = 0; i < nitems(control); i++) {
		r = req(10 + i, control[i]);
		if (strcmp(control[i], "pair") == 0) {
			nvlist_add_string(r, "device",
			    "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
			nvlist_add_bool(r, "can-show", true);
			nvlist_add_bool(r, "can-enter", true);
		} else if (strcmp(control[i], "gatt-read") == 0) {
			nvlist_add_string(r, "device",
			    "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
			nvlist_add_number(r, "generation", 1);
			nvlist_add_number(r, "handle", 1);
		} else if (strcmp(control[i], "forget") == 0 ||
		    strcmp(control[i], "gatt-list") == 0 ||
		    strcmp(control[i], "connect") == 0 ||
		    strcmp(control[i], "disconnect") == 0)
			nvlist_add_string(r, "device",
			    "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
		else if (strcmp(control[i], "device-set") == 0) {
			nvlist_add_string(r, "device",
			    "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
			nvlist_add_bool(r, "reconnect", false);
		} else if (strcmp(control[i], "adapter-set") == 0)
			nvlist_add_bool(r, "on", false);
		else if (strcmp(control[i], "refresh") == 0)
			nvlist_add_string(r, "reason", "adapters");
		else if (strcmp(control[i], "answer") == 0 ||
		    strcmp(control[i], "cancel") == 0)
			nvlist_add_number(r, "request", 1);
		put(v, r);
		expect_done(v, 10 + i, "not-permitted");
	}
	ATF_CHECK_EQ(0, fake.nid);		/* no refresh */
	put(v, req(21, "adapters"));		/* View may list them */
	expect_done(v, 21, "ok");
	ATF_CHECK_EQ(0, fake.nscan);
	ATF_CHECK_EQ(0, fake.npair);
	ATF_CHECK_EQ(0, fake.nconnect);
	r = req(40, "gatt-write");		/* Control (F6b2a) */
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_number(r, "generation", 1);
	nvlist_add_number(r, "handle", 3);
	nvlist_add_bool(r, "response", true);
	put(v, r);
	expect_done(v, 40, "not-permitted");
	ATF_CHECK_EQ(0, fake.ngatt_write);

	/* Root: all of them. */
	a = conn(0);
	r = req(1, "hello");
	nvlist_add_number(r, "version", CLIENT_VERSION);
	put(a, r);
	if ((m = expect(a, 1, "ok")) != NULL) {
		ATF_CHECK_STREQ("control", nvlist_get_string(m, "level"));
		nvlist_destroy(m);
	}
	put(a, req(5, "scan"));
	turn();
	ATF_CHECK_EQ(1, fake.nscan);
	r = req(6, "answer");
	nvlist_add_number(r, "request", 5);
	put(a, r);
	expect_done(a, 6, "bad-request");	/* no question waits */
	r = req(7, "forget");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	put(a, r);
	expect_done(a, 7, "no-device");
	r = req(8, "pair");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_bool(r, "can-show", true);
	nvlist_add_bool(r, "can-enter", true);
	put(a, r);
	expect_done(a, 8, "no-device");
	r = req(13, "connect");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	put(a, r);
	expect_done(a, 13, "no-device");
	r = req(14, "disconnect");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	put(a, r);
	expect_done(a, 14, "no-device");
	r = req(15, "device-set");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_string(r, "alias", "Desk");
	put(a, r);
	expect_done(a, 15, "no-device");
	put(a, req(16, "adapters"));
	expect_done(a, 16, "ok");
	r = req(17, "refresh");
	nvlist_add_string(r, "reason", "resume");
	put(a, r);
	expect_done(a, 17, "ok");
	r = req(18, "adapter-set");
	nvlist_add_bool(r, "on", true);	/* already */
	put(a, r);
	expect_done(a, 18, "ok");
	/* An id in use, keys unknown, missing or of the wrong type. */
	r = req(5, "devices");
	put(a, r);
	expect_done(a, 5, "bad-request");
	r = req(9, "devices");
	nvlist_add_string(r, "colour", "blue");
	put(a, r);
	expect_done(a, 9, "bad-request");
	r = req(9, "pair");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	put(a, r);
	expect_done(a, 9, "bad-request");
	r = req(9, "watch");
	nvlist_add_string(r, "on", "yes");
	put(a, r);
	expect_done(a, 9, "bad-request");
	r = req(9, "forget");
	nvlist_add_string(r, "device", "not an id");
	put(a, r);
	expect_done(a, 9, "bad-request");
	r = req(9, "devices");
	nvlist_add_string(r, "adapter", "00:11:22:aa:bb:cd");
	put(a, r);
	expect_done(a, 9, "no-adapter");
	r = req(9, "devices");
	nvlist_add_string(r, "adapter", "00:11:22:AA:BB:CC");
	put(a, r);
	expect_done(a, 9, "ok");
	r = req(0, "devices");
	put(a, r);
	expect_done(a, 0, "bad-request");
	r = req(5, "cancel");
	nvlist_add_number(r, "request", 5);
	put(a, r);
	expect_done(a, 5, "bad-request");	/* 5 is the scan's */
	r = req(11, "cancel");
	nvlist_add_number(r, "request", 5);
	put(a, r);
	expect_done(a, 5, "cancelled");
	expect_done(a, 11, "ok");
	r = req(12, "cancel");
	nvlist_add_number(r, "request", 99);	/* ended, or never was */
	put(a, r);
	expect_done(a, 12, "ok");
	nothing(a);
	nothing(v);
	close(v);
	close(a);
	teardown();
}

/* Known devices, in parts. */
ATF_TC_WITHOUT_HEAD(devices);
ATF_TC_BODY(devices, tc)
{
	struct device_store_device d;
	const nvlist_t * const *items;
	nvlist_t *r, *m;
	char name[16];
	size_t n;
	int i, a;

	for (i = 0; i < 20; i++) {
		snprintf(name, sizeof(name), "Device %d", i);
		mkrec(&d, (uint8_t)(i + 1), name);
		if (i == 3) {
			strlcpy(d.kind, "mouse", sizeof(d.kind));
			strlcpy(d.abilities, "pointer,keyboard",
			    sizeof(d.abilities));
		}
		preload(&d);
	}
	setup();
	a = conn(0);
	hello(a);
	put(a, req(2, "devices"));
	if ((m = expect(a, 2, "ok")) != NULL) {
		items = nvlist_get_nvlist_array(m, "items", &n);
		ATF_CHECK_EQ(CLIENT_ITEMS_MAX, n);
		ATF_CHECK_EQ(16, nvlist_get_number(m, "next"));
		ATF_CHECK_STREQ("01010101010101010101010101010101",
		    nvlist_get_string(items[0], "device"));
		ATF_CHECK_STREQ("c0:00:00:00:00:01",
		    nvlist_get_string(items[0], "address"));
		ATF_CHECK_STREQ("00:11:22:aa:bb:cc",
		    nvlist_get_string(items[0], "adapter"));
		ATF_CHECK_STREQ("Device 0", nvlist_get_string(items[0],
		    "name"));
		ATF_CHECK_STREQ("unknown", nvlist_get_string(items[0],
		    "kind"));
		ATF_CHECK_STREQ("mouse", nvlist_get_string(items[3], "kind"));
		/* abilities (F3b): a list, left out when there are none. */
		ATF_CHECK(!nvlist_exists(items[0], "abilities"));
		if (nvlist_exists_string_array(items[3], "abilities")) {
			const char * const *ab;
			size_t nab;

			ab = nvlist_get_string_array(items[3], "abilities",
			    &nab);
			ATF_CHECK_EQ(2, nab);
			ATF_CHECK_STREQ("pointer", ab[0]);
			ATF_CHECK_STREQ("keyboard", ab[nab > 1 ? 1 : 0]);
		} else
			ATF_CHECK_MSG(false, "no abilities");
		ATF_CHECK(nvlist_get_bool(items[0], "paired"));
		ATF_CHECK(!nvlist_get_bool(items[0], "connected"));
		ATF_CHECK(nvlist_get_bool(items[0], "reconnect"));
		/* Only while its key is refused (G9b) */
		ATF_CHECK(!nvlist_exists(items[0], "key-refused"));
		/* battery (F6a): only while connected */
		ATF_CHECK(!nvlist_exists(items[0], "battery"));
		nvlist_destroy(m);
	}
	r = req(3, "devices");
	nvlist_add_number(r, "from", 16);
	put(a, r);
	if ((m = expect(a, 3, "ok")) != NULL) {
		items = nvlist_get_nvlist_array(m, "items", &n);
		ATF_CHECK_EQ(4, n);
		ATF_CHECK(!nvlist_exists(m, "next"));
		nvlist_destroy(m);
	}
	r = req(4, "devices");
	nvlist_add_number(r, "from", 500);
	put(a, r);
	if ((m = expect(a, 4, "ok")) != NULL) {
		ATF_CHECK(!nvlist_exists(m, "items"));
		nvlist_destroy(m);
	}
	close(a);
	teardown();
}

/* An event of this kind, or NULL. */
static nvlist_t *
expect_event(int fd, const char *kind)
{
	nvlist_t *m;

	turn();
	if ((m = get(fd)) == NULL) {
		ATF_CHECK_MSG(false, "no %s event", kind);
		return (NULL);
	}
	if (!nvlist_exists_string(m, "event") ||
	    strcmp(nvlist_get_string(m, "event"), kind) != 0) {
		ATF_CHECK_MSG(false, "not a %s event", kind);
		nvlist_destroy(m);
		return (NULL);
	}
	return (m);
}

/*
 * Task E6a through the socket: device-set and the alias in events and
 * lists, cleaned; connect and its cancel, also by a client going away;
 * disconnect.  The rules themselves are daemon_test's.
 */
ATF_TC_WITHOUT_HEAD(device_requests);
ATF_TC_BODY(device_requests, tc)
{
	struct device_store_device d;
	const nvlist_t * const *items;
	const char * const *f;
	nvlist_t *r, *m;
	size_t n, i;
	bool seen;
	int a, b;

	mkrec(&d, 0xa1, "Mouse");
	preload(&d);
	setup();
	a = conn(0);
	r = req(1, "hello");
	nvlist_add_number(r, "version", CLIENT_VERSION);
	put(a, r);
	if ((m = expect(a, 1, "ok")) != NULL) {
		f = nvlist_get_string_array(m, "features", &n);
		for (i = 0, seen = false; i < n; i++)
			seen |= strcmp(f[i], "device-set") == 0;
		ATF_CHECK(seen);
		nvlist_destroy(m);
	}
	r = req(2, "watch");
	nvlist_add_bool(r, "on", true);
	put(a, r);
	expect_done(a, 2, "ok");
	/* An alias with a control character: cleaned, then saved. */
	r = req(3, "device-set");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_string(r, "alias", "Desk\x01mouse");
	put(a, r);
	if ((m = expect_event(a, "device")) != NULL) {
		ATF_CHECK_STREQ("Desk\xef\xbf\xbdmouse",
		    nvlist_get_string(m, "alias"));
		ATF_CHECK_STREQ("Mouse", nvlist_get_string(m, "name"));
		nvlist_destroy(m);
	}
	expect_done(a, 3, "ok");
	put(a, req(4, "devices"));
	if ((m = expect(a, 4, "ok")) != NULL) {
		items = nvlist_get_nvlist_array(m, "items", &n);
		ATF_REQUIRE_EQ(1, n);
		ATF_CHECK_STREQ("Desk\xef\xbf\xbdmouse",
		    nvlist_get_string(items[0], "alias"));
		nvlist_destroy(m);
	}
	{
		/* Saved already cleaned (D121). */
		struct device_store_device s;
		char file[DEVICE_STORE_NAME_SIZE], path[128];
		char buf[DEVICE_STORE_FILE_MAX];
		ssize_t len;
		int fd;

		device_store_file(d.id, ".device", file);
		snprintf(path, sizeof(path), "%s/%s", DIR_NAME, file);
		ATF_REQUIRE((fd = open(path, O_RDONLY)) >= 0);
		ATF_REQUIRE((len = read(fd, buf, sizeof(buf))) > 0);
		close(fd);
		ATF_REQUIRE_EQ(0, device_store_parse(buf, (size_t)len, &s,
		    NULL));
		ATF_CHECK_EQ(12, (int)s.alias_len);
		ATF_CHECK(memcmp(s.alias, "Desk\xef\xbf\xbdmouse", 12) == 0);
		explicit_bzero(&s, sizeof(s));
	}
	/* Empty: no alias any more; reconnect off. */
	r = req(5, "device-set");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_string(r, "alias", "");
	nvlist_add_bool(r, "reconnect", false);
	put(a, r);
	if ((m = expect_event(a, "device")) != NULL) {
		ATF_CHECK(!nvlist_exists(m, "alias"));
		ATF_CHECK(!nvlist_get_bool(m, "reconnect"));
		nvlist_destroy(m);
	}
	expect_done(a, 5, "ok");
	/* connect, then cancel: the engine's request is cancelled. */
	r = req(6, "connect");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	put(a, r);
	turn();
	ATF_CHECK_EQ(1, fake.nconnect);
	nothing(a);
	r = req(7, "cancel");
	nvlist_add_number(r, "request", 6);
	put(a, r);
	turn();
	ATF_CHECK_EQ(1, fake.ncancel);
	ATF_CHECK_EQ(fake.connect_req, fake.cancel_req);
	ev_done(fake.connect_req, ECANCELED);
	expect_done(a, 7, "ok");
	expect_done(a, 6, "cancelled");
	/* connect, then the client goes: cancelled too. */
	b = conn(0);
	hello(b);
	r = req(2, "connect");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	put(b, r);
	turn();
	ATF_CHECK_EQ(2, fake.nconnect);
	close(b);
	turn();
	ATF_CHECK_EQ(2, fake.ncancel);
	ATF_CHECK_EQ(fake.connect_req, fake.cancel_req);
	ev_done(fake.connect_req, ECANCELED);
	turn();
	/* disconnect: at once. */
	r = req(8, "disconnect");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	put(a, r);
	expect_done(a, 8, "ok");
	nothing(a);
	close(a);
	teardown();
}

/* A GATT write whose engine request ends with this error and code. */
static void
gatt_write_fails(int a, uint64_t id, int error, uint8_t code,
    const char *word)
{
	struct engine_event e;
	nvlist_t *r, *m;

	r = req(id, "gatt-write");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_number(r, "generation", 9);
	nvlist_add_number(r, "handle", 3);
	nvlist_add_binary(r, "value", "\x01", 1);
	nvlist_add_bool(r, "response", true);
	put(a, r);
	turn();
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_DONE;
	e.req = fake.gatt_write_req;
	e.error = error;
	e.reason = code;
	fake_event(&e);
	if ((m = expect(a, id, word)) != NULL) {
		ATF_CHECK_EQ(error == EIO, nvlist_exists_number(m, "code"));
		if (nvlist_exists_number(m, "code"))
			ATF_CHECK_EQ(code, nvlist_get_number(m, "code"));
		nvlist_destroy(m);
	}
}

/* A GATT read whose engine request ends with this error and code. */
static void
gatt_read_fails(int a, uint64_t id, int error, uint8_t code,
    const char *word)
{
	struct engine_event e;
	nvlist_t *r, *m;

	r = req(id, "gatt-read");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_number(r, "generation", 9);
	nvlist_add_number(r, "handle", 3);
	put(a, r);
	turn();
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_DONE;
	e.req = fake.gatt_read_req;
	e.error = error;
	e.reason = code;
	fake_event(&e);
	if ((m = expect(a, id, word)) != NULL) {
		ATF_CHECK_EQ(error == EIO, nvlist_exists_number(m, "code"));
		if (nvlist_exists_number(m, "code"))
			ATF_CHECK_EQ(code, nvlist_get_number(m, "code"));
		ATF_CHECK(!nvlist_exists(m, "value"));
		nvlist_destroy(m);
	}
}

/*
 * gatt-list in pages, with the attributes as section 4 gives them, and
 * gatt-read with its value and errors (task F6b1, D169).  The rules are
 * daemon_test's and le_test's.
 */
ATF_TC_WITHOUT_HEAD(gatt_requests);
ATF_TC_BODY(gatt_requests, tc)
{
	struct device_store_device d;
	const nvlist_t * const *items;
	struct engine_event e;
	const void *v;
	nvlist_t *r, *m;
	size_t n, i;
	int a;

	mkrec(&d, 0xa1, "Mouse");
	preload(&d);
	setup();
	a = conn(0);
	hello(a);
	/* Not connected yet */
	r = req(2, "gatt-list");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	put(a, r);
	expect_done(a, 2, "not-connected");
	r = req(3, "connect");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	put(a, r);
	turn();
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_CONNECTED;
	e.dev = fake.connect_dev.dev;
	fake_event(&e);
	ev_done(fake.connect_req, 0);
	expect_done(a, 3, "ok");

	/* 20 attributes: 16, then the rest */
	fake.gen = 9;
	fake.nattrs = 20;
	for (i = 0; i < 20; i++) {
		fake.attrs[i].handle = (uint16_t)(i + 1);
		fake.attrs[i].type = ENGINE_ATTR_DESCRIPTOR;
		fake.attrs[i].uuid16 = 0x2902;
	}
	fake.attrs[0].type = ENGINE_ATTR_SERVICE;
	fake.attrs[0].uuid16 = 0x180f;
	fake.attrs[0].end = 2;
	fake.attrs[1].type = ENGINE_ATTR_CHARACTERISTIC;
	fake.attrs[1].uuid16 = 0;
	for (i = 0; i < 16; i++)
		fake.attrs[1].uuid[i] = (uint8_t)i;
	fake.attrs[1].props = 0x12;
	fake.attrs[2].hid = true;
	r = req(4, "gatt-list");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	put(a, r);
	turn();
	ATF_REQUIRE_EQ(1, fake.ngatt_list);
	nothing(a);
	ev_done(fake.gatt_list_req, 0);
	if ((m = expect(a, 4, "ok")) != NULL) {
		ATF_CHECK_EQ(9, nvlist_get_number(m, "generation"));
		ATF_CHECK_EQ(16, nvlist_get_number(m, "next"));
		items = nvlist_get_nvlist_array(m, "items", &n);
		ATF_REQUIRE_EQ(16, n);
		ATF_CHECK_EQ(1, nvlist_get_number(items[0], "handle"));
		ATF_CHECK_STREQ("service", nvlist_get_string(items[0],
		    "type"));
		ATF_CHECK_STREQ("180f", nvlist_get_string(items[0], "uuid"));
		ATF_CHECK_EQ(2, nvlist_get_number(items[0], "end"));
		ATF_CHECK(!nvlist_exists(items[0], "properties"));
		ATF_CHECK_STREQ("characteristic", nvlist_get_string(items[1],
		    "type"));
		ATF_CHECK_STREQ("0f0e0d0c-0b0a-0908-0706-050403020100",
		    nvlist_get_string(items[1], "uuid"));
		ATF_CHECK_EQ(0x12, nvlist_get_number(items[1], "properties"));
		ATF_CHECK(!nvlist_exists(items[1], "closed"));
		ATF_CHECK_STREQ("descriptor", nvlist_get_string(items[2],
		    "type"));
		ATF_CHECK(nvlist_get_bool(items[2], "closed"));
		nvlist_destroy(m);
	}
	r = req(5, "gatt-list");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_number(r, "from", 16);
	put(a, r);
	turn();
	ev_done(fake.gatt_list_req, 0);
	if ((m = expect(a, 5, "ok")) != NULL) {
		items = nvlist_get_nvlist_array(m, "items", &n);
		ATF_REQUIRE_EQ(4, n);
		ATF_CHECK_EQ(17, nvlist_get_number(items[0], "handle"));
		ATF_CHECK(!nvlist_exists(m, "next"));
		nvlist_destroy(m);
	}

	/* A read, with its value */
	r = req(6, "gatt-read");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_number(r, "generation", 9);
	nvlist_add_number(r, "handle", 3);
	put(a, r);
	turn();
	ATF_REQUIRE_EQ(1, fake.ngatt_read);
	ATF_CHECK(fake.gatt_read_gen == 9 && fake.gatt_read_handle == 3);
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_GATT_VALUE;
	e.req = fake.gatt_read_req;
	e.dev = fake.connect_dev.dev;
	e.report.len = 2;
	e.report.data[0] = 0x55;
	fake_event(&e);
	ev_done(fake.gatt_read_req, 0);
	if ((m = expect(a, 6, "ok")) != NULL) {
		v = nvlist_get_binary(m, "value", &n);
		ATF_CHECK(n == 2 && ((const uint8_t *)v)[0] == 0x55);
		nvlist_destroy(m);
	}
	nothing(a);

	/* Errors */
	gatt_read_fails(a, 7, ESTALE, 0, "stale");
	gatt_read_fails(a, 8, EPERM, 0, "not-allowed");
	gatt_read_fails(a, 9, ENOENT, 0, "bad-request");
	gatt_read_fails(a, 10, EIO, 0x0a, "device-error");
	gatt_read_fails(a, 11, EIO, 0x0f, "needs-pairing");
	gatt_read_fails(a, 12, EIO, 0x05, "needs-pairing");
	gatt_read_fails(a, 13, ETIMEDOUT, 0, "timed-out");
	r = req(14, "gatt-read");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_number(r, "generation", 9);
	nvlist_add_number(r, "handle", 0x10000);
	put(a, r);
	expect_done(a, 14, "bad-request");
	r = req(15, "gatt-list");
	nvlist_add_string(r, "device", "b2b2b2b2b2b2b2b2b2b2b2b2b2b2b2b2");
	put(a, r);
	expect_done(a, 15, "no-device");
	nothing(a);

	/* An empty value read: the reply has no value key (libnv) */
	r = req(16, "gatt-read");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_number(r, "generation", 9);
	nvlist_add_number(r, "handle", 3);
	put(a, r);
	turn();
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_GATT_VALUE;
	e.req = fake.gatt_read_req;
	e.dev = fake.connect_dev.dev;
	fake_event(&e);
	ev_done(fake.gatt_read_req, 0);
	if ((m = expect(a, 16, "ok")) != NULL) {
		ATF_CHECK(!nvlist_exists(m, "value"));
		nvlist_destroy(m);
	}

	/* Writes (task F6b2a, D177) */
	r = req(17, "gatt-write");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_number(r, "generation", 9);
	nvlist_add_number(r, "handle", 3);
	nvlist_add_binary(r, "value", "\x0a\x0b", 2);
	nvlist_add_bool(r, "response", true);
	put(a, r);
	turn();
	ATF_REQUIRE_EQ(1, fake.ngatt_write);
	ATF_CHECK(fake.gatt_write_gen == 9 && fake.gatt_write_handle == 3 &&
	    fake.gatt_write_response && fake.gatt_write_len == 2 &&
	    memcmp(fake.gatt_write_value, "\x0a\x0b", 2) == 0);
	nothing(a);
	ev_done(fake.gatt_write_req, 0);
	if ((m = expect(a, 17, "ok")) != NULL) {
		ATF_CHECK(!nvlist_exists(m, "value"));
		nvlist_destroy(m);
	}
	r = req(18, "gatt-write");		/* empty: no value key */
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_number(r, "generation", 9);
	nvlist_add_number(r, "handle", 3);
	nvlist_add_bool(r, "response", false);
	put(a, r);
	turn();
	ATF_REQUIRE_EQ(2, fake.ngatt_write);
	ATF_CHECK(fake.gatt_write_len == 0 && !fake.gatt_write_response);
	ev_done(fake.gatt_write_req, 0);
	expect_done(a, 18, "ok");
	gatt_write_fails(a, 19, EPERM, 0, "not-allowed");
	gatt_write_fails(a, 20, EMSGSIZE, 0, "bad-request");
	gatt_write_fails(a, 21, ESTALE, 0, "stale");
	gatt_write_fails(a, 22, EIO, 0x03, "device-error");
	gatt_write_fails(a, 23, EIO, 0x05, "needs-pairing");
	ATF_CHECK_EQ(7, fake.ngatt_write);
	r = req(24, "gatt-write");		/* 513 octets */
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_number(r, "generation", 9);
	nvlist_add_number(r, "handle", 3);
	{
		uint8_t big[513];

		memset(big, 0x5a, sizeof(big));
		nvlist_add_binary(r, "value", big, sizeof(big));
	}
	nvlist_add_bool(r, "response", true);
	put(a, r);
	expect_done(a, 24, "bad-request");
	r = req(25, "gatt-write");		/* no response key */
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_number(r, "generation", 9);
	nvlist_add_number(r, "handle", 3);
	put(a, r);
	expect_done(a, 25, "bad-request");
	ATF_CHECK_EQ(7, fake.ngatt_write);
	nothing(a);
	close(a);
	teardown();
}

/* An adapter event: present with this name and power, or removed. */
static void
expect_adapter(int fd, bool removed, bool on, const char *name)
{
	nvlist_t *m;

	if ((m = expect_event(fd, "adapter")) == NULL)
		return;
	ATF_CHECK_STREQ("00:11:22:aa:bb:cc", nvlist_get_string(m, "address"));
	ATF_CHECK_EQ(removed, nvlist_exists_bool(m, "removed"));
	if (!removed) {
		ATF_CHECK_EQ(on, nvlist_get_bool(m, "on"));
		ATF_CHECK(nvlist_get_bool(m, "default"));
		ATF_CHECK_STREQ("ubt0", nvlist_get_string(m, "unit"));
		if (name != NULL)
			ATF_CHECK_STREQ(name, nvlist_get_string(m, "name"));
	}
	nvlist_destroy(m);
}

/*
 * Task E6b through the socket: adapters, the name cleaned and saved,
 * no default, off ending scans and refusing radio requests,
 * refresh, and the adapter going and coming (D123).  The rules
 * themselves are daemon_test's.
 */
ATF_TC_WITHOUT_HEAD(adapter_requests);
ATF_TC_BODY(adapter_requests, tc)
{
	static const char *const want[] = { "adapters", "adapter-set",
	    "refresh" };
	struct device_store_device d;
	const nvlist_t * const *items;
	const char * const *f;
	nvlist_t *r, *m;
	size_t n, i, k;
	bool seen;
	int a;

	mkrec(&d, 0xa1, "Mouse");
	preload(&d);
	setup();
	a = conn(0);
	r = req(1, "hello");
	nvlist_add_number(r, "version", CLIENT_VERSION);
	put(a, r);
	if ((m = expect(a, 1, "ok")) != NULL) {
		f = nvlist_get_string_array(m, "features", &n);
		for (k = 0; k < nitems(want); k++) {
			for (i = 0, seen = false; i < n; i++)
				seen |= strcmp(f[i], want[k]) == 0;
			ATF_CHECK_MSG(seen, "no %s", want[k]);
		}
		nvlist_destroy(m);
	}
	r = req(2, "watch");
	nvlist_add_bool(r, "on", true);
	put(a, r);
	expect_done(a, 2, "ok");
	put(a, req(3, "adapters"));
	if ((m = expect(a, 3, "ok")) != NULL) {
		items = nvlist_get_nvlist_array(m, "items", &n);
		ATF_REQUIRE_EQ(1, n);
		ATF_CHECK_STREQ("00:11:22:aa:bb:cc",
		    nvlist_get_string(items[0], "address"));
		ATF_CHECK_STREQ("ubt0", nvlist_get_string(items[0], "unit"));
		ATF_CHECK_STREQ("host (ubt0)",
		    nvlist_get_string(items[0], "name"));
		ATF_CHECK(nvlist_get_bool(items[0], "on"));
		ATF_CHECK(nvlist_get_bool(items[0], "default"));
		ATF_CHECK(!nvlist_exists(m, "next"));
		nvlist_destroy(m);
	}
	r = req(4, "adapters");
	nvlist_add_number(r, "from", 1);
	put(a, r);
	if ((m = expect(a, 4, "ok")) != NULL) {
		ATF_CHECK(!nvlist_exists(m, "items"));
		nvlist_destroy(m);
	}
	/* A name with a control character: cleaned, then saved. */
	r = req(5, "adapter-set");
	nvlist_add_string(r, "name", "Desk\x01");
	put(a, r);
	expect_adapter(a, false, true, "Desk\xef\xbf\xbd");
	expect_done(a, 5, "ok");
	ATF_CHECK_STREQ("Desk\xef\xbf\xbd", fake.name);
	{
		char buf[128];
		ssize_t len;
		int fd;

		ATF_REQUIRE((fd = open(DIR_NAME "/adapter", O_RDONLY)) >= 0);
		ATF_REQUIRE((len = read(fd, buf, sizeof(buf) - 1)) > 0);
		close(fd);
		buf[len] = '\0';
		ATF_CHECK_STREQ("bluetooth-adapter 0\nname Desk%ef%bf%bd\n"
		    "end\n", buf);
	}
	/* No default until Phase 3; something to set; this adapter. */
	r = req(6, "adapter-set");
	nvlist_add_bool(r, "default", true);
	put(a, r);
	expect_done(a, 6, "bad-request");
	put(a, req(7, "adapter-set"));
	expect_done(a, 7, "bad-request");
	/* G2b2b: ssp alone, saved. */
	r = req(17, "adapter-set");
	nvlist_add_bool(r, "ssp", false);
	nvlist_add_bool(r, "on", true);
	put(a, r);
	expect_done(a, 17, "bad-request");
	r = req(18, "adapter-set");
	nvlist_add_bool(r, "ssp", false);
	put(a, r);
	expect_adapter(a, false, true, "Desk\xef\xbf\xbd");
	expect_done(a, 18, "ok");
	{
		char buf[128];
		ssize_t len;
		int fd;

		ATF_REQUIRE((fd = open(DIR_NAME "/adapter", O_RDONLY)) >= 0);
		ATF_REQUIRE((len = read(fd, buf, sizeof(buf) - 1)) > 0);
		close(fd);
		buf[len] = '\0';
		ATF_CHECK_STREQ("bluetooth-adapter 1\nname Desk%ef%bf%bd\n"
		    "ssp off\nend\n", buf);
	}
	r = req(8, "adapter-set");
	nvlist_add_string(r, "adapter", "00:11:22:aa:bb:cd");
	nvlist_add_bool(r, "on", false);
	put(a, r);
	expect_done(a, 8, "no-adapter");
	r = req(9, "refresh");
	nvlist_add_string(r, "reason", "boot");
	put(a, r);
	expect_done(a, 9, "bad-request");
	put(a, req(9, "refresh"));
	expect_done(a, 9, "bad-request");
	/* Off while scanning: the scan ends, the adapter stops scanning. */
	put(a, req(10, "scan"));
	turn();
	ATF_CHECK_EQ(1, fake.nscan);
	ev_done(fake.scan_req, 0);
	turn();
	r = req(11, "adapter-set");
	nvlist_add_bool(r, "on", false);
	put(a, r);
	expect_done(a, 10, "adapter-off");
	expect_adapter(a, false, false, NULL);
	expect_done(a, 11, "ok");
	ATF_CHECK_EQ(2, fake.nscan);
	ATF_CHECK(!fake.scan_on);
	ev_done(fake.scan_req, 0);
	turn();
	/* Off: radio requests refused. */
	put(a, req(12, "scan"));
	expect_done(a, 12, "adapter-off");
	r = req(13, "connect");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	put(a, r);
	expect_done(a, 13, "adapter-off");
	ATF_CHECK_EQ(2, fake.nscan);
	ATF_CHECK_EQ(0, fake.nconnect);
	r = req(14, "adapter-set");
	nvlist_add_bool(r, "on", true);
	put(a, r);
	expect_adapter(a, false, true, NULL);
	expect_done(a, 14, "ok");
	/* The adapter goes, found by refresh: scans end, none is listed. */
	put(a, req(15, "scan"));
	turn();
	ATF_CHECK_EQ(3, fake.nscan);
	ev_done(fake.scan_req, 0);
	turn();
	fake.id_error = fake.new_error = ENXIO;
	r = req(16, "refresh");
	nvlist_add_string(r, "reason", "adapters");
	put(a, r);
	expect_done(a, 15, "no-adapter");
	expect_adapter(a, true, false, NULL);
	expect_done(a, 16, "ok");
	put(a, req(17, "adapters"));
	if ((m = expect(a, 17, "ok")) != NULL) {
		ATF_CHECK(!nvlist_exists(m, "items"));
		nvlist_destroy(m);
	}
	put(a, req(18, "scan"));
	expect_done(a, 18, "no-adapter");
	r = req(19, "adapter-set");
	nvlist_add_bool(r, "on", false);
	put(a, r);
	expect_done(a, 19, "no-adapter");
	/* Back, a second later: its saved name again. */
	fake.id_error = fake.new_error = 0;
	fake.node_id = fake.now_id = 0x11;
	now_++;
	r = req(20, "refresh");
	nvlist_add_string(r, "reason", "resume");
	put(a, r);
	expect_adapter(a, false, true, "Desk\xef\xbf\xbd");
	expect_done(a, 20, "ok");
	nothing(a);
	close(a);
	teardown();
}

/* Scans are shared; found devices go to scanning clients only. */
ATF_TC_WITHOUT_HEAD(scanning);
ATF_TC_BODY(scanning, tc)
{
	nvlist_t *m, *r;
	int a, b, v;

	setup();
	a = conn(0);
	b = conn(0);
	v = conn(1001);
	hello(a);
	hello(b);
	hello(v);
	put(a, req(2, "scan"));
	put(b, req(2, "scan"));
	turn();
	ATF_CHECK_EQ(1, fake.nscan);
	ATF_CHECK(fake.scan_on);
	ev_done(fake.scan_req, 0);
	ev_found(0x55, "Mouse", 5, 0x03c2);
	turn();
	if ((m = get(a)) != NULL) {
		ATF_CHECK_STREQ("found", nvlist_get_string(m, "event"));
		ATF_CHECK_STREQ("Mouse", nvlist_get_string(m, "name"));
		ATF_CHECK_STREQ("mouse", nvlist_get_string(m, "kind"));
		ATF_CHECK_STREQ("le", nvlist_get_string(m, "transport"));
		ATF_CHECK(!nvlist_exists_number(m, "class"));
		ATF_CHECK_EQ(-50, (int64_t)nvlist_get_number(m, "signal"));
		ATF_CHECK(!nvlist_get_bool(m, "paired"));
		ATF_CHECK_STREQ("c0:00:00:00:00:55",
		    nvlist_get_string(m, "address"));
		nvlist_destroy(m);
	} else
		ATF_CHECK_MSG(false, "a: no found event");
	if ((m = get(b)) != NULL)
		nvlist_destroy(m);
	else
		ATF_CHECK_MSG(false, "b: no found event");
	nothing(v);
	/* One stops: the adapter goes on for the other. */
	r = req(3, "cancel");
	nvlist_add_number(r, "request", 2);
	put(a, r);
	expect_done(a, 2, "cancelled");
	expect_done(a, 3, "ok");
	ATF_CHECK_EQ(1, fake.nscan);
	now_++;
	ev_found(0x55, "Mouse", 5, 0x03c2);
	turn();
	nothing(a);
	if ((m = get(b)) != NULL)
		nvlist_destroy(m);
	/* The other stops: the adapter stops. */
	r = req(3, "cancel");
	nvlist_add_number(r, "request", 2);
	put(b, r);
	expect_done(b, 2, "cancelled");
	expect_done(b, 3, "ok");
	ATF_CHECK_EQ(2, fake.nscan);
	ATF_CHECK(!fake.scan_on);
	/* A scan asked for while stopping starts again after. */
	put(a, req(4, "scan"));
	turn();
	ATF_CHECK_EQ(2, fake.nscan);
	now_++;
	ev_found(0x56, "Late", 4, 0);	/* the old scan's, not this one's */
	turn();
	nothing(a);
	ev_done(fake.scan_req, 0);
	turn();
	ATF_CHECK_EQ(3, fake.nscan);
	ATF_CHECK(fake.scan_on);
	/* The adapter refuses: every scan ends with it. */
	put(b, req(5, "scan"));
	ev_done(fake.scan_req, EIO);
	turn();
	expect_done(a, 4, "failed");
	expect_done(b, 5, "failed");
	close(a);
	close(b);
	close(v);
	teardown();
}

/* Test 6: a client that goes away during a scan and a pairing. */
ATF_TC_WITHOUT_HEAD(client_gone);
ATF_TC_BODY(client_gone, tc)
{
	nvlist_t *m, *r;
	char id[2 * DAEMON_ID_SIZE + 1];
	int a, b;

	setup();
	a = conn(0);
	b = conn(0);
	hello(a);
	hello(b);
	put(a, req(2, "scan"));
	turn();
	ev_done(fake.scan_req, 0);
	ev_found(0x66, "New", 3, 0);
	turn();
	ATF_REQUIRE((m = get(a)) != NULL);
	strlcpy(id, nvlist_get_string(m, "device"), sizeof(id));
	nvlist_destroy(m);
	r = req(3, "pair");
	nvlist_add_string(r, "device", id);
	nvlist_add_bool(r, "can-show", true);
	nvlist_add_bool(r, "can-enter", false);
	put(a, r);
	turn();
	ATF_REQUIRE_EQ(1, fake.npair);
	/* Another pairing meanwhile: busy. */
	r = req(2, "pair");
	nvlist_add_string(r, "device", id);
	nvlist_add_bool(r, "can-show", true);
	nvlist_add_bool(r, "can-enter", false);
	put(b, r);
	expect_done(b, 2, "busy");
	close(a);
	turn();
	ATF_CHECK_EQ(1, fake.ncancel);
	ATF_CHECK_EQ(fake.pair_req, fake.cancel_req);
	ATF_CHECK_EQ(2, fake.nscan);
	ATF_CHECK(!fake.scan_on);
	ev_done(fake.pair_req, ECANCELED);
	ev_done(fake.scan_req, 0);
	turn();
	nothing(b);
	close(b);
	teardown();
}

/*
 * client.md test 8, each question answered, refused, ignored and
 * cancelled (F8): show-code here (and answered in pair_through);
 * enter-pin here, cancelled in pair_compare; compare in pair_compare.
 * LE compare and enter-code are not built.
 */
ATF_TC_WITHOUT_HEAD(questions);
ATF_TC_BODY(questions, tc)
{
	struct engine_event e;
	nvlist_t *m, *r;
	char id[2 * DAEMON_ID_SIZE + 1];
	int a;

	setup();
	a = conn(0);
	hello(a);
	put(a, req(2, "scan"));
	turn();
	ev_done(fake.scan_req, 0);
	ev_found(0x66, "Keys", 4, 0x03c1);
	turn();
	ATF_REQUIRE((m = get(a)) != NULL);
	ATF_CHECK_STREQ("keyboard", nvlist_get_string(m, "kind"));
	strlcpy(id, nvlist_get_string(m, "device"), sizeof(id));
	nvlist_destroy(m);
	/* Without agreement: needs-confirmation. */
	r = req(3, "pair");
	nvlist_add_string(r, "device", id);
	nvlist_add_bool(r, "can-show", true);
	nvlist_add_bool(r, "can-enter", false);
	put(a, r);
	turn();
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_NEEDS_AGREEMENT;
	e.req = fake.pair_req;
	e.dev = fake.pair_dev.dev;
	fake_event(&e);
	turn();
	ATF_CHECK(!fake.answer_yes);
	ev_done(fake.pair_req, EPERM);
	expect_done(a, 3, "needs-confirmation");
	/* A code to show, then cancelled. */
	r = req(4, "pair");
	nvlist_add_string(r, "device", id);
	nvlist_add_bool(r, "can-show", true);
	nvlist_add_bool(r, "can-enter", false);
	nvlist_add_bool(r, "agreed", true);
	put(a, r);
	turn();
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_QUESTION;
	e.req = fake.pair_req;
	e.dev = fake.pair_dev.dev;
	e.question = ENGINE_Q_SHOW_CODE;
	e.code = 42;
	e.seconds = 25;
	fake_event(&e);
	turn();
	if ((m = get(a)) != NULL) {
		ATF_CHECK_STREQ("question", nvlist_get_string(m, "event"));
		ATF_CHECK_EQ(4, nvlist_get_number(m, "id"));
		ATF_CHECK_STREQ("show-code", nvlist_get_string(m, "kind"));
		ATF_CHECK_STREQ("000042", nvlist_get_string(m, "code"));
		ATF_CHECK_EQ(25, nvlist_get_number(m, "seconds"));
		nvlist_destroy(m);
	} else
		ATF_CHECK_MSG(false, "no question");
	r = req(5, "cancel");
	nvlist_add_number(r, "request", 4);
	put(a, r);
	expect_done(a, 5, "ok");
	ATF_CHECK_EQ(fake.pair_req, fake.cancel_req);
	ev_done(fake.pair_req, ECANCELED);
	expect_done(a, 4, "cancelled");
	/* Ignored: the engine's time runs out. */
	r = req(6, "pair");
	nvlist_add_string(r, "device", id);
	nvlist_add_bool(r, "can-show", true);
	nvlist_add_bool(r, "can-enter", false);
	nvlist_add_bool(r, "agreed", true);
	put(a, r);
	turn();
	ev_done(fake.pair_req, ETIMEDOUT);
	expect_done(a, 6, "timed-out");
	/* G2b2b: enter-pin, and the answer's code checked. */
	r = req(7, "pair");
	nvlist_add_string(r, "device", id);
	nvlist_add_bool(r, "can-show", true);
	nvlist_add_bool(r, "can-enter", true);
	nvlist_add_bool(r, "agreed", true);
	put(a, r);
	turn();
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_QUESTION;
	e.req = fake.pair_req;
	e.dev = fake.pair_dev.dev;
	e.question = ENGINE_Q_ENTER_PIN;
	e.seconds = 25;
	fake_event(&e);
	turn();
	if ((m = get(a)) != NULL) {
		ATF_CHECK_STREQ("question", nvlist_get_string(m, "event"));
		ATF_CHECK_EQ(7, nvlist_get_number(m, "id"));
		ATF_CHECK_STREQ("enter-pin", nvlist_get_string(m, "kind"));
		ATF_CHECK(!nvlist_exists(m, "code"));
		ATF_CHECK_EQ(25, nvlist_get_number(m, "seconds"));
		nvlist_destroy(m);
	} else
		ATF_CHECK_MSG(false, "no question");
	r = req(8, "answer");
	nvlist_add_number(r, "request", 7);
	nvlist_add_string(r, "code", "");
	put(a, r);
	expect_done(a, 8, "bad-request");
	r = req(9, "answer");
	nvlist_add_number(r, "request", 7);
	nvlist_add_string(r, "code", "0123456789abcdefX");
	put(a, r);
	expect_done(a, 9, "bad-request");
	r = req(10, "answer");
	nvlist_add_number(r, "request", 7);
	nvlist_add_bool(r, "accept", true);	/* a PIN, not a yes */
	put(a, r);
	expect_done(a, 10, "bad-request");
	r = req(11, "answer");			/* LE: no PIN to take */
	nvlist_add_number(r, "request", 7);
	nvlist_add_string(r, "code", "0000");
	put(a, r);
	expect_done(a, 11, "bad-request");
	ev_done(fake.pair_req, ETIMEDOUT);
	expect_done(a, 7, "timed-out");
	/* Refused by the device. */
	r = req(7, "pair");
	nvlist_add_string(r, "device", id);
	nvlist_add_bool(r, "can-show", true);
	nvlist_add_bool(r, "can-enter", false);
	nvlist_add_bool(r, "agreed", true);
	put(a, r);
	turn();
	ev_done(fake.pair_req, EAUTH);
	expect_done(a, 7, "rejected");
	close(a);
	teardown();
}

/*
 * keyboard-without-code (F3b, D144): a keyboard by its Appearance
 * paired with no code to show, warned of in the pair reply; and with
 * a code, not.
 */
static void
pair_through(int a, uint64_t rid, const char *id, bool code)
{
	struct engine_event e;
	nvlist_t *r, *m;

	r = req(rid, "pair");
	nvlist_add_string(r, "device", id);
	nvlist_add_bool(r, "can-show", true);
	nvlist_add_bool(r, "can-enter", false);
	nvlist_add_bool(r, "agreed", true);
	put(a, r);
	turn();
	if (code) {
		memset(&e, 0, sizeof(e));
		e.kind = ENGINE_QUESTION;
		e.req = fake.pair_req;
		e.dev = fake.pair_dev.dev;
		e.question = ENGINE_Q_SHOW_CODE;
		e.code = 42;
		e.seconds = 25;
		fake_event(&e);
		turn();
		if ((m = get(a)) != NULL)
			nvlist_destroy(m);	/* the question */
	}
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_KEYS;
	e.req = fake.pair_req;
	e.dev = fake.pair_dev.dev;
	e.keys.key.present = true;
	memset(e.keys.key.ltk, 0x77, ENGINE_KEY_SIZE);
	e.keys.key.size = 16;
	e.keys.key.sc = true;
	fake_event(&e);
	ev_done(fake.pair_req, 0);
	if ((m = expect(a, rid, "ok")) != NULL) {
		if (code)
			ATF_CHECK(!nvlist_exists(m, "warnings"));
		else if (nvlist_exists_string_array(m, "warnings"))
			ATF_CHECK_STREQ("keyboard-without-code",
			    nvlist_get_string_array(m, "warnings", NULL)[0]);
		else
			ATF_CHECK_MSG(false, "no warning");
		nvlist_destroy(m);
	}
}

ATF_TC_WITHOUT_HEAD(pair_warnings);
ATF_TC_BODY(pair_warnings, tc)
{
	nvlist_t *m;
	char id[2 * DAEMON_ID_SIZE + 1], id2[2 * DAEMON_ID_SIZE + 1];
	int a;

	setup();
	a = conn(0);
	hello(a);
	put(a, req(2, "scan"));
	turn();
	ev_done(fake.scan_req, 0);
	ev_found(0x66, "Keys", 4, 0x03c1);
	ev_found(0x67, "Keys", 4, 0x03c1);
	turn();
	ATF_REQUIRE((m = get(a)) != NULL);
	strlcpy(id, nvlist_get_string(m, "device"), sizeof(id));
	nvlist_destroy(m);
	ATF_REQUIRE((m = get(a)) != NULL);
	strlcpy(id2, nvlist_get_string(m, "device"), sizeof(id2));
	nvlist_destroy(m);
	pair_through(a, 3, id, false);
	pair_through(a, 4, id2, true);
	close(a);
	teardown();
}

/* Device events go to watchers only, with their warnings. */
ATF_TC_WITHOUT_HEAD(watching);
ATF_TC_BODY(watching, tc)
{
	struct device_store_device d;
	struct engine_event e;
	nvlist_t *m, *r;
	int w, n;

	mkrec(&d, 0xa1, "Mouse");
	preload(&d);
	setup();
	w = conn(1001);
	n = conn(0);
	hello(w);
	hello(n);
	r = req(2, "watch");
	nvlist_add_bool(r, "on", true);
	put(w, r);
	expect_done(w, 2, "ok");
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_KEY_REFUSED;
	e.dev = fake.list[0].dev;
	fake_event(&e);
	turn();
	if ((m = get(w)) != NULL) {
		ATF_CHECK_STREQ("device", nvlist_get_string(m, "event"));
		ATF_CHECK_STREQ("a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1",
		    nvlist_get_string(m, "device"));
		ATF_CHECK_STREQ("key-refused", nvlist_get_string_array(m,
		    "warnings", NULL)[0]);
		ATF_CHECK(nvlist_exists_bool(m, "key-refused") &&
		    nvlist_get_bool(m, "key-refused"));
		nvlist_destroy(m);
	} else
		ATF_CHECK_MSG(false, "no device event");
	nothing(n);
	r = req(3, "forget");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	put(n, r);
	expect_done(n, 3, "ok");
	turn();
	if ((m = get(w)) != NULL) {
		ATF_CHECK(nvlist_get_bool(m, "removed"));
		nvlist_destroy(m);
	} else
		ATF_CHECK_MSG(false, "no removed event");
	r = req(4, "watch");
	nvlist_add_bool(r, "on", false);
	put(w, r);
	expect_done(w, 4, "ok");
	close(w);
	close(n);
	teardown();
}

/* Test 2: messages in pieces and several at once, both ways. */
ATF_TC_WITHOUT_HEAD(pieces);
ATF_TC_BODY(pieces, tc)
{
	struct device_store_device d;
	nvlist_t *m, *r;
	char name[DEVICE_STORE_NAME_MAX + 1];
	uint8_t *buf;
	size_t len, i, n;
	int a, size;

	/* 16 devices with long names make a long reply. */
	for (i = 0; i < 16; i++) {
		memset(name, 'n', DEVICE_STORE_NAME_MAX);
		name[DEVICE_STORE_NAME_MAX] = '\0';
		mkrec(&d, (uint8_t)(i + 1), name);
		preload(&d);
	}
	setup();
	a = conn(0);
	size = 2048;
	ATF_REQUIRE_EQ(0, setsockopt(a, SOL_SOCKET, SO_RCVBUF, &size,
	    sizeof(size)));
	/* A request byte by byte. */
	r = req(1, "hello");
	nvlist_add_number(r, "version", CLIENT_VERSION);
	ATF_REQUIRE((buf = nvlist_pack(r, &len)) != NULL);
	nvlist_destroy(r);
	for (i = 0; i < len; i++) {
		ATF_REQUIRE_EQ(1, send(a, buf + i, 1,
		    i == len - 1 ? MSG_EOR : 0));
		turn();
	}
	free(buf);
	expect_done(a, 1, "ok");
	/* Three at once. */
	put(a, req(2, "devices"));
	put(a, req(3, "devices"));
	r = req(4, "watch");
	nvlist_add_bool(r, "on", true);
	put(a, r);
	turn();
	/* Replies longer than the client's buffer arrive whole. */
	for (i = 2; i <= 3; i++) {
		if ((m = expect(a, i, "ok")) != NULL) {
			(void)nvlist_get_nvlist_array(m, "items", &n);
			ATF_CHECK_EQ(16, n);
			ATF_CHECK(nvlist_size(m) > (size_t)size);
			nvlist_destroy(m);
		}
	}
	expect_done(a, 4, "ok");
	close(a);
	teardown();
}

/* Test 1: damaged, cut, oversized and random messages. */
ATF_TC_WITHOUT_HEAD(damaged);
ATF_TC_BODY(damaged, tc)
{
	nvlist_t *m, *r, *inner;
	uint8_t junk[CLIENT_IN_MAX + 64], *buf;
	size_t len, i, cut;
	int a, b, j;

	setup();
	a = conn(0);
	hello(a);
	b = conn(0);
	hello(b);
	/* A message cut at every length. */
	r = req(5, "devices");
	nvlist_add_number(r, "from", 0);
	ATF_REQUIRE((buf = nvlist_pack(r, &len)) != NULL);
	nvlist_destroy(r);
	for (cut = 1; cut < len; cut++) {
		ATF_REQUIRE_EQ((ssize_t)cut, send(b, buf, cut, MSG_EOR));
		turn();
		while ((m = get(b)) != NULL) {
			ATF_CHECK_STREQ("bad-request",
			    nvlist_get_string(m, "error"));
			nvlist_destroy(m);
		}
	}
	/* Every byte changed. */
	for (i = 0; i < len; i++) {
		uint8_t save = buf[i];

		buf[i] ^= 0xff;
		ATF_REQUIRE_EQ((ssize_t)len, send(b, buf, len, MSG_EOR));
		buf[i] = save;
		turn();
		while ((m = get(b)) != NULL)
			nvlist_destroy(m);
	}
	free(buf);
	/* Random messages. */
	srandom(7);
	for (j = 0; j < 2000; j++) {
		len = 1 + (size_t)random() % 200;
		for (i = 0; i < len; i++)
			junk[i] = (uint8_t)random();
		ATF_REQUIRE_EQ((ssize_t)len, send(b, junk, len, MSG_EOR));
		if (j % 50 == 0) {
			turn();
			while ((m = get(b)) != NULL)
				nvlist_destroy(m);
		}
	}
	turn();
	while ((m = get(b)) != NULL)
		nvlist_destroy(m);
	/* An nvlist inside, and a key with no id or op. */
	r = req(6, "devices");
	inner = nvlist_create(0);
	nvlist_add_number(inner, "x", 1);
	nvlist_move_nvlist(r, "from", inner);
	put(b, r);
	expect_done(b, 6, "bad-request");
	r = nvlist_create(0);
	nvlist_add_string(r, "op", "devices");
	put(b, r);
	expect_done(b, 0, "bad-request");
	/* The requests of task E6a, broken. */
	r = req(7, "connect");				/* no device */
	put(b, r);
	expect_done(b, 7, "bad-request");
	r = req(7, "disconnect");			/* not a string */
	nvlist_add_number(r, "device", 1);
	put(b, r);
	expect_done(b, 7, "bad-request");
	r = req(7, "connect");				/* not an ID */
	nvlist_add_string(r, "device", "a1a1");
	put(b, r);
	expect_done(b, 7, "bad-request");
	r = req(7, "device-set");			/* nothing to set */
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	put(b, r);
	expect_done(b, 7, "bad-request");
	r = req(7, "device-set");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_number(r, "alias", 3);
	put(b, r);
	expect_done(b, 7, "bad-request");
	r = req(7, "device-set");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_string(r, "reconnect", "yes");
	put(b, r);
	expect_done(b, 7, "bad-request");
	r = req(7, "device-set");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_bool(r, "reconnect", true);
	nvlist_add_bool(r, "colour", true);
	put(b, r);
	expect_done(b, 7, "bad-request");
	r = req(7, "device-set");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	inner = nvlist_create(0);
	nvlist_add_number(inner, "x", 1);
	nvlist_move_nvlist(r, "alias", inner);
	put(b, r);
	expect_done(b, 7, "bad-request");
	ATF_CHECK_EQ(0, fake.nconnect);
	ATF_CHECK_EQ(0, fake.ndisconnect);
	/* The requests of task E6b, broken. */
	r = req(7, "adapter-set");			/* nothing to set */
	put(b, r);
	expect_done(b, 7, "bad-request");
	r = req(7, "adapter-set");			/* not a bool */
	nvlist_add_string(r, "on", "no");
	put(b, r);
	expect_done(b, 7, "bad-request");
	r = req(7, "adapter-set");			/* not a string */
	nvlist_add_number(r, "name", 5);
	put(b, r);
	expect_done(b, 7, "bad-request");
	r = req(7, "adapter-set");			/* not until Phase 3 */
	nvlist_add_bool(r, "default", true);
	nvlist_add_bool(r, "on", false);
	put(b, r);
	expect_done(b, 7, "bad-request");
	r = req(7, "adapter-set");
	nvlist_add_number(r, "adapter", 1);
	nvlist_add_bool(r, "on", false);
	put(b, r);
	expect_done(b, 7, "bad-request");
	r = req(7, "adapter-set");
	inner = nvlist_create(0);
	nvlist_add_number(inner, "x", 1);
	nvlist_move_nvlist(r, "name", inner);
	put(b, r);
	expect_done(b, 7, "bad-request");
	put(b, req(7, "refresh"));			/* no reason */
	expect_done(b, 7, "bad-request");
	r = req(7, "refresh");
	nvlist_add_bool(r, "reason", true);
	put(b, r);
	expect_done(b, 7, "bad-request");
	r = req(7, "refresh");
	nvlist_add_string(r, "reason", "adapters\nresume");
	put(b, r);
	expect_done(b, 7, "bad-request");
	r = req(7, "adapters");
	nvlist_add_string(r, "from", "0");
	put(b, r);
	expect_done(b, 7, "bad-request");
	ATF_CHECK_EQ(0, fake.nid);
	ATF_CHECK_EQ(0, fake.nreconnect - 1);		/* only at start */
	ATF_CHECK_STREQ("", fake.name);
	/* The other client noticed nothing. */
	put(a, req(2, "devices"));
	expect_done(a, 2, "ok");
	nothing(a);
	/* Too long: that client is closed, and the other goes on. */
	memset(junk, 'x', sizeof(junk));
	for (i = 0; i < sizeof(junk); i += 1024) {
		(void)send(b, junk + i, 1024, MSG_DONTWAIT | MSG_NOSIGNAL);
		turn();
	}
	turn();
	while ((m = get(b)) != NULL)
		nvlist_destroy(m);
	ATF_CHECK_EQ(0, recv(b, junk, sizeof(junk), MSG_DONTWAIT));
	put(a, req(3, "devices"));
	expect_done(a, 3, "ok");
	close(a);
	close(b);
	teardown();
}

/* Test 5: a client that never reads gets lost, and delays nobody. */
ATF_TC_WITHOUT_HEAD(slow_client);
ATF_TC_BODY(slow_client, tc)
{
	nvlist_t *m;
	uint64_t lost;
	int s, a, i, size, found, total;

	setup();
	s = conn(0);
	size = 4096;
	ATF_REQUIRE_EQ(0, setsockopt(s, SOL_SOCKET, SO_RCVBUF, &size,
	    sizeof(size)));
	hello(s);
	a = conn(0);
	hello(a);
	put(s, req(2, "scan"));
	turn();
	ev_done(fake.scan_req, 0);
	turn();
	for (i = 0; i < 2000; i++) {
		ev_found((uint8_t)i, "Thing", 5, 0);
		now_++;
		if (i % 100 == 0) {
			turn();
			put(a, req(10 + i, "devices"));
			expect_done(a, 10 + i, "ok");
		}
	}
	turn();
	/* Now it reads: some found, then one lost with the count. */
	found = 0;
	lost = 0;
	for (total = 0; total < 5000; total++) {
		if ((m = get(s)) == NULL)
			break;
		if (strcmp(nvlist_get_string(m, "event"), "found") == 0)
			found++;
		else if (strcmp(nvlist_get_string(m, "event"), "lost") == 0)
			lost += nvlist_get_number(m, "count");
		nvlist_destroy(m);
	}
	ATF_CHECK(found > 0);
	ATF_CHECK(lost > 0);
	ATF_CHECK_EQ_MSG(2000, found + (int)lost, "%d found, %ju lost",
	    found, (uintmax_t)lost);
	close(s);
	close(a);
	teardown();
}

/*
 * Replies a client does not read: past CLIENT_REPLIES_BYTES_MAX it is
 * closed, and others notice nothing.
 */
ATF_TC_WITHOUT_HEAD(replies_unread);
ATF_TC_BODY(replies_unread, tc)
{
	nvlist_t *m;
	void *buf;
	size_t len;
	int s, a, i, size, closed, got;

	setup();
	s = conn(1000);
	size = 4096;
	ATF_REQUIRE_EQ(0, setsockopt(s, SOL_SOCKET, SO_RCVBUF, &size,
	    sizeof(size)));
	hello(s);
	a = conn(0);
	hello(a);
	m = req(2, "devices");
	ATF_REQUIRE((buf = nvlist_pack(m, &len)) != NULL);
	nvlist_destroy(m);
	/* Each reply is small: far more than the limit's worth is asked. */
	closed = 0;
	for (i = 0; i < 20000 && !closed; i++) {
		if (send(s, buf, len, MSG_EOR | MSG_NOSIGNAL) !=
		    (ssize_t)len)
			closed = 1;
		if (i % 32 == 31)
			turn();
	}
	free(buf);
	turn();
	/* What was sent comes, then the end, well before all 20000. */
	for (got = 0; (m = get(s)) != NULL; got++)
		nvlist_destroy(m);
	ATF_CHECK_MSG(got < 20000 - 1, "%d replies", got);
	ATF_CHECK_EQ(0, recv(s, &size, 1, MSG_DONTWAIT));
	put(a, req(3, "devices"));
	expect_done(a, 3, "ok");
	close(s);
	close(a);
	teardown();
}

/* --- Watches (task F6b2b, D201) --- */

#define	DEV_A1	"a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1"

static void
put_watch(int fd, uint64_t id, uint64_t handle, bool on)
{
	nvlist_t *r = req(id, "gatt-watch");

	nvlist_add_string(r, "device", DEV_A1);
	nvlist_add_number(r, "generation", 9);
	nvlist_add_number(r, "handle", handle);
	nvlist_add_bool(r, "on", on);
	put(fd, r);
	turn();
}

static void
ev_value(uint16_t handle, const void *v, size_t len)
{
	struct engine_event e;

	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_GATT_NOTIFY;
	e.dev = fake.connect_dev.dev;
	e.code = handle;
	e.report.len = (uint16_t)len;
	memcpy(e.report.data, v, len);
	fake_event(&e);
}

/* The next message is a value event: handle's, len octets of v. */
static void
expect_value(int fd, uint16_t handle, const void *v, size_t len)
{
	const void *got;
	nvlist_t *m;
	size_t n = 0;

	if ((m = expect_event(fd, "value")) == NULL)
		return;
	ATF_CHECK_STREQ(DEV_A1, nvlist_get_string(m, "device"));
	ATF_CHECK_EQ(handle, nvlist_get_number(m, "handle"));
	ATF_CHECK_EQ(len > 0, nvlist_exists_binary(m, "value"));
	if (nvlist_exists_binary(m, "value")) {
		got = nvlist_get_binary(m, "value", &n);
		ATF_CHECK(n == len && memcmp(got, v, len) == 0);
	}
	nvlist_destroy(m);
}

/* A known device, connected through client a. */
static void
connect_a1(int a)
{
	struct engine_event e;
	nvlist_t *r;

	r = req(3, "connect");
	nvlist_add_string(r, "device", DEV_A1);
	put(a, r);
	turn();
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_CONNECTED;
	e.dev = fake.connect_dev.dev;
	fake_event(&e);
	ev_done(fake.connect_req, 0);
	expect_done(a, 3, "ok");
}

/*
 * gatt-watch through the socket: its keys and level, two clients
 * watching one value (client.md test 10), busy, limit, values only to
 * watchers, a client going, and gatt-ended.  The counting is
 * daemon_test's, the device's side le_test's.
 */
ATF_TC_WITHOUT_HEAD(gatt_watch);
ATF_TC_BODY(gatt_watch, tc)
{
	struct device_store_device d;
	const char * const *f;
	struct engine_event e;
	uint32_t r1, r2;
	nvlist_t *r, *m;
	size_t n, i;
	bool seen;
	int a, b, c, v, offs;

	mkrec(&d, 0xa1, "Mouse");
	preload(&d);
	setup();
	a = conn(0);
	r = req(1, "hello");
	nvlist_add_number(r, "version", CLIENT_VERSION);
	put(a, r);
	if ((m = expect(a, 1, "ok")) != NULL) {
		f = nvlist_get_string_array(m, "features", &n);
		for (i = 0, seen = false; i < n; i++)
			seen |= strcmp(f[i], "gatt-watch") == 0;
		ATF_CHECK(seen);
		nvlist_destroy(m);
	}
	b = conn(0);
	hello(b);
	v = conn(1001);
	hello(v);
	connect_a1(a);

	/* View may not; bad keys */
	put_watch(v, 2, 3, true);
	expect_done(v, 2, "not-permitted");
	r = req(4, "gatt-watch");
	nvlist_add_string(r, "device", DEV_A1);
	nvlist_add_number(r, "generation", 9);
	nvlist_add_number(r, "handle", 3);
	put(a, r);				/* no on */
	expect_done(a, 4, "bad-request");
	put_watch(a, 5, 0, true);
	expect_done(a, 5, "bad-request");
	put_watch(a, 6, 0x10000, true);
	expect_done(a, 6, "bad-request");
	r = req(7, "gatt-watch");
	nvlist_add_string(r, "device", DEV_A1);
	nvlist_add_number(r, "generation", 0);
	nvlist_add_number(r, "handle", 3);
	nvlist_add_bool(r, "on", true);
	put(a, r);
	expect_done(a, 7, "bad-request");
	ATF_CHECK_EQ(0, fake.ngatt_watch_on);

	/* Two clients, one value; busy while the first waits */
	put_watch(a, 10, 3, true);
	ATF_REQUIRE_EQ(1, fake.ngatt_watch_on);
	r1 = fake.gatt_watch_req;
	put_watch(b, 20, 3, true);
	ATF_REQUIRE_EQ(2, fake.ngatt_watch_on);
	r2 = fake.gatt_watch_req;
	put_watch(a, 11, 3, false);
	expect_done(a, 11, "busy");
	nothing(a);
	nothing(b);
	ev_done(r1, 0);
	ev_done(r2, 0);
	expect_done(a, 10, "ok");
	expect_done(b, 20, "ok");
	put_watch(a, 12, 3, true);		/* watched: nothing asked */
	expect_done(a, 12, "ok");
	ATF_CHECK_EQ(2, fake.ngatt_watch_on);

	/* Values: to both watchers, none to others; empty: no key */
	ev_value(3, "t1", 2);
	ev_value(4, "no", 2);
	expect_value(a, 3, "t1", 2);
	expect_value(b, 3, "t1", 2);
	ev_value(3, "", 0);
	expect_value(a, 3, "", 0);
	expect_value(b, 3, "", 0);
	nothing(a);
	nothing(b);
	nothing(v);

	/* Off for one: the other still gets them; off again is ok */
	put_watch(a, 13, 3, false);
	expect_done(a, 13, "ok");
	put_watch(a, 14, 3, false);
	expect_done(a, 14, "ok");
	ATF_CHECK_EQ(0, fake.ngatt_watch_off);
	ev_value(3, "t2", 2);
	expect_value(b, 3, "t2", 2);
	nothing(a);

	/* The device refuses: device-error and its code; no watch kept */
	put_watch(a, 15, 5, true);
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_DONE;
	e.req = fake.gatt_watch_req;
	e.error = EIO;
	e.reason = 0x03;
	fake_event(&e);
	if ((m = expect(a, 15, "device-error")) != NULL) {
		ATF_CHECK_EQ(3, nvlist_get_number(m, "code"));
		nvlist_destroy(m);
	}
	ev_value(5, "x", 1);
	nothing(a);

	/* A client going before its answer: taken back once it comes */
	c = conn(0);
	hello(c);
	put_watch(c, 30, 7, true);
	r1 = fake.gatt_watch_req;
	close(c);
	turn();
	offs = fake.ngatt_watch_off;
	ev_done(r1, 0);
	turn();
	ATF_CHECK_EQ(offs + 1, fake.ngatt_watch_off);
	ATF_CHECK_EQ(7, fake.gatt_watch_handle);

	/* CLIENT_WATCHES_MAX each; the daemon's 16 handles a device */
	put_watch(a, 40, 3, true);
	ev_done(fake.gatt_watch_req, 0);
	expect_done(a, 40, "ok");
	for (i = 0; i < CLIENT_WATCHES_MAX - 1; i++) {
		put_watch(a, 41 + i, 100 + i, true);
		ev_done(fake.gatt_watch_req, 0);
		expect_done(a, 41 + i, "ok");
	}
	put_watch(a, 60, 200, true);
	expect_done(a, 60, "limit");
	put_watch(b, 21, 200, true);		/* 16 handles already */
	expect_done(b, 21, "limit");

	/* a goes: its watches end, b's stays */
	offs = fake.ngatt_watch_off;
	close(a);
	turn();
	ATF_CHECK_EQ(offs + CLIENT_WATCHES_MAX - 1, fake.ngatt_watch_off);
	ev_value(3, "t3", 2);
	expect_value(b, 3, "t3", 2);

	/* The link goes: gatt-ended to b only, and its watch is gone */
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_DISCONNECTED;
	e.dev = fake.connect_dev.dev;
	fake_event(&e);
	if ((m = expect_event(b, "gatt-ended")) != NULL) {
		ATF_CHECK_STREQ(DEV_A1, nvlist_get_string(m, "device"));
		nvlist_destroy(m);
	}
	nothing(b);
	nothing(v);
	put_watch(b, 22, 3, false);		/* not watched now */
	expect_done(b, 22, "ok");
	close(b);
	close(v);
	teardown();
}

/*
 * Task F6b2c: gatt-changed to the clients that watched the device only,
 * their watches gone with it; an on still waiting answered stale.
 */
ATF_TC_WITHOUT_HEAD(gatt_changed);
ATF_TC_BODY(gatt_changed, tc)
{
	struct device_store_device d;
	struct engine_event e;
	uint32_t r;
	nvlist_t *m;
	int a, b, offs;

	mkrec(&d, 0xa1, "Mouse");
	preload(&d);
	setup();
	a = conn(0);
	hello(a);
	b = conn(0);
	hello(b);
	connect_a1(a);
	put_watch(a, 10, 3, true);
	ev_done(fake.gatt_watch_req, 0);
	expect_done(a, 10, "ok");
	put_watch(a, 11, 4, true);
	r = fake.gatt_watch_req;
	put_watch(b, 20, 5, true);		/* b's only one waits */
	ATF_CHECK_EQ(r + 1, fake.gatt_watch_req);
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_GATT_CHANGED;
	e.dev = fake.connect_dev.dev;
	fake_event(&e);
	ev_done(r, ESTALE);
	ev_done(r + 1, ESTALE);
	if ((m = expect_event(a, "gatt-changed")) != NULL) {
		ATF_CHECK_STREQ(DEV_A1, nvlist_get_string(m, "device"));
		nvlist_destroy(m);
	}
	expect_done(a, 11, "stale");
	expect_done(b, 20, "stale");		/* no event: it watched none */
	nothing(a);
	nothing(b);
	offs = fake.ngatt_watch_off;
	put_watch(a, 12, 3, false);		/* not watched now */
	expect_done(a, 12, "ok");
	ATF_CHECK_EQ(offs, fake.ngatt_watch_off);
	ev_value(3, "t3", 2);
	nothing(a);
	close(a);
	close(b);
	teardown();
}

/* gatt-changed is never dropped, even behind values that were. */
ATF_TC_WITHOUT_HEAD(gatt_changed_not_dropped);
ATF_TC_BODY(gatt_changed_not_dropped, tc)
{
	struct device_store_device d;
	struct engine_event e;
	nvlist_t *m;
	uint64_t lost;
	int s, i, size, total, empty, changed;
	uint8_t x;

	mkrec(&d, 0xa1, "Mouse");
	preload(&d);
	setup();
	s = conn(0);
	size = 4096;
	ATF_REQUIRE_EQ(0, setsockopt(s, SOL_SOCKET, SO_RCVBUF, &size,
	    sizeof(size)));
	hello(s);
	connect_a1(s);
	put_watch(s, 10, 3, true);
	ev_done(fake.gatt_watch_req, 0);
	expect_done(s, 10, "ok");
	for (i = 0; i < 2000; i++) {
		x = (uint8_t)i;
		ev_value(3, &x, 1);
		if (i % 100 == 0)
			turn();
	}
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_GATT_CHANGED;
	e.dev = fake.connect_dev.dev;
	fake_event(&e);
	turn();
	lost = 0;
	changed = 0;
	for (total = 0, empty = 0; total < 5000 && empty < 3; total++) {
		if ((m = get(s)) == NULL) {
			turn();
			empty++;
			continue;
		}
		empty = 0;
		if (strcmp(nvlist_get_string(m, "event"), "lost") == 0)
			lost += nvlist_get_number(m, "count");
		else if (strcmp(nvlist_get_string(m, "event"),
		    "gatt-changed") == 0)
			changed++;
		nvlist_destroy(m);
	}
	ATF_CHECK(lost > 0);
	ATF_CHECK_EQ(1, changed);
	close(s);
	teardown();
}

/* Values to a client that does not read: some dropped, and counted. */
ATF_TC_WITHOUT_HEAD(gatt_values_lost);
ATF_TC_BODY(gatt_values_lost, tc)
{
	struct device_store_device d;
	nvlist_t *m;
	uint64_t lost;
	int s, i, size, values, total, empty;
	uint8_t x;

	mkrec(&d, 0xa1, "Mouse");
	preload(&d);
	setup();
	s = conn(0);
	size = 4096;
	ATF_REQUIRE_EQ(0, setsockopt(s, SOL_SOCKET, SO_RCVBUF, &size,
	    sizeof(size)));
	hello(s);
	connect_a1(s);
	put_watch(s, 10, 3, true);
	ev_done(fake.gatt_watch_req, 0);
	expect_done(s, 10, "ok");
	for (i = 0; i < 2000; i++) {
		x = (uint8_t)i;
		ev_value(3, &x, 1);
		if (i % 100 == 0)
			turn();
	}
	turn();
	values = 0;
	lost = 0;
	for (total = 0, empty = 0; total < 5000 && empty < 3; total++) {
		if ((m = get(s)) == NULL) {
			turn();		/* what waits in the daemon */
			empty++;
			continue;
		}
		empty = 0;
		if (strcmp(nvlist_get_string(m, "event"), "value") == 0)
			values++;
		else if (strcmp(nvlist_get_string(m, "event"), "lost") == 0)
			lost += nvlist_get_number(m, "count");
		nvlist_destroy(m);
	}
	ATF_CHECK(values > 0);
	ATF_CHECK(lost > 0);
	ATF_CHECK_EQ_MSG(2000, values + (int)lost, "%d values, %ju lost",
	    values, (uintmax_t)lost);
	close(s);
	teardown();
}

static int
count_fds(void)
{
	int fd, n;

	for (fd = n = 0; fd < 1024; fd++)
		if (fcntl(fd, F_GETFD) != -1)
			n++;
	return (n);
}

/* Test 7: descriptors sent by a client do not build up. */
ATF_TC_WITHOUT_HEAD(descriptors);
ATF_TC_BODY(descriptors, tc)
{
	union {
		struct cmsghdr	hdr;
		char		buf[CMSG_SPACE(8 * sizeof(int))];
	} cm;
	struct msghdr mh;
	struct iovec iov;
	nvlist_t *r, *m;
	uint8_t *buf;
	size_t len;
	int a, i, j, fds[8], before;

	setup();
	a = conn(0);
	hello(a);
	for (j = 0; j < 8; j++)
		ATF_REQUIRE((fds[j] = open("/dev/null", O_RDONLY)) >= 0);
	before = count_fds();
	r = req(2, "devices");
	ATF_REQUIRE((buf = nvlist_pack(r, &len)) != NULL);
	nvlist_destroy(r);
	for (i = 0; i < 50; i++) {
		memset(&mh, 0, sizeof(mh));
		memset(&cm, 0, sizeof(cm));
		iov.iov_base = buf;
		iov.iov_len = len;
		mh.msg_iov = &iov;
		mh.msg_iovlen = 1;
		mh.msg_control = cm.buf;
		mh.msg_controllen = sizeof(cm.buf);
		cm.hdr.cmsg_len = CMSG_LEN(8 * sizeof(int));
		cm.hdr.cmsg_level = SOL_SOCKET;
		cm.hdr.cmsg_type = SCM_RIGHTS;
		memcpy(CMSG_DATA(&cm.hdr), fds, sizeof(fds));
		ATF_REQUIRE_EQ((ssize_t)len, sendmsg(a, &mh, MSG_EOR));
		turn();
		ATF_REQUIRE((m = get(a)) != NULL);
		nvlist_destroy(m);
	}
	free(buf);
	ATF_CHECK_EQ(before, count_fds());
	for (j = 0; j < 8; j++)
		close(fds[j]);
	close(a);
	teardown();
}

/* Test 9: names with control characters, bad UTF-8 and terminal codes. */
static void
clean(const char *in, size_t len, const char *want)
{
	char out[CLIENT_NAME_MAX + 1];

	client_clean_name((const uint8_t *)in, len, out);
	ATF_CHECK_MSG(strcmp(out, want) == 0, "\"%s\", not \"%s\"", out,
	    want);
}

#define	R	"\xef\xbf\xbd"	/* U+FFFD */

ATF_TC_WITHOUT_HEAD(names);
ATF_TC_BODY(names, tc)
{
	char in[400], out[CLIENT_NAME_MAX + 1], want[CLIENT_NAME_MAX + 1];
	nvlist_t *m;
	size_t i;
	int a;

	clean("Mouse", 5, "Mouse");
	clean("Souris \xc3\xa9", 9, "Souris \xc3\xa9");
	clean("\x1b[31mred", 8, R "[31mred");		/* ESC */
	clean("a\x00" "b", 3, "a" R "b");
	clean("tab\there", 8, "tab" R "here");
	clean("\x7f", 1, R);
	clean("\xc2\x9b" "2J", 4, R "2J");		/* C1 CSI */
	clean("\xc0\x80", 2, R R);			/* overlong */
	clean("\xe0\x80\xaf", 3, R R R);		/* overlong */
	clean("\xed\xa0\x80", 3, R R R);		/* surrogate */
	clean("\xf4\x90\x80\x80", 4, R R R R);		/* above 10FFFF */
	clean("\xf5", 1, R);
	clean("\x80", 1, R);
	clean("\xe2\x82", 2, R R);			/* cut short */
	clean("\xf0\x9f\x96\xb1", 4, "\xf0\x9f\x96\xb1");	/* a mouse */
	clean("", 0, "");
	/* Cut whole at 248 bytes: 82 characters of 3 bytes are 246. */
	for (i = 0; i < 100; i++)
		memcpy(in + 3 * i, "\xe2\x82\xac", 3);
	client_clean_name((const uint8_t *)in, 300, out);
	ATF_CHECK_EQ(246, strlen(out));
	memset(in, 'z', 300);
	client_clean_name((const uint8_t *)in, 300, out);
	ATF_CHECK_EQ(CLIENT_NAME_MAX, strlen(out));

	/* As a client gets it. */
	setup();
	a = conn(0);
	hello(a);
	put(a, req(2, "scan"));
	turn();
	ev_done(fake.scan_req, 0);
	ev_found(0x77, "\x1b]0;owned\x07", 10, 0);
	turn();
	if ((m = get(a)) != NULL) {
		snprintf(want, sizeof(want), R "]0;owned" R);
		ATF_CHECK_STREQ(want, nvlist_get_string(m, "name"));
		nvlist_destroy(m);
	} else
		ATF_CHECK_MSG(false, "no found event");
	close(a);
	teardown();
}

/* The level hello gives this client. */
static void
expect_level(int fd, const char *level)
{
	nvlist_t *r = req(1, "hello"), *m;

	nvlist_add_number(r, "version", CLIENT_VERSION);
	put(fd, r);
	if ((m = expect(fd, 1, "ok")) != NULL) {
		ATF_CHECK_STREQ(level, nvlist_get_string(m, "level"));
		nvlist_destroy(m);
	}
}

/* Section 3 and test 3: the group bluetooth gives what root has. */
ATF_TC_WITHOUT_HEAD(group_control);
ATF_TC_BODY(group_control, tc)
{
	static const gid_t member[] = { 1001, 0, 5, GROUP };
	static const gid_t other[] = { 1001, 0, 5, 920 };
	nvlist_t *r;
	int g, o;

	setup();
	g = conn_groups(1001, member, nitems(member));
	o = conn_groups(1002, other, nitems(other));
	expect_level(g, "control");
	expect_level(o, "view");
	/* Every Control request: as root gets it (test levels). */
	put(g, req(5, "scan"));
	turn();
	ATF_CHECK_EQ(1, fake.nscan);
	r = req(6, "answer");
	nvlist_add_number(r, "request", 5);
	put(g, r);
	expect_done(g, 6, "bad-request");
	r = req(7, "forget");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	put(g, r);
	expect_done(g, 7, "no-device");
	r = req(8, "pair");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_bool(r, "can-show", true);
	nvlist_add_bool(r, "can-enter", true);
	put(g, r);
	expect_done(g, 8, "no-device");
	r = req(9, "cancel");
	nvlist_add_number(r, "request", 5);
	put(g, r);
	expect_done(g, 5, "cancelled");		/* the scan's own reply */
	expect_done(g, 9, "ok");
	r = req(10, "connect");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	put(g, r);
	expect_done(g, 10, "no-device");
	r = req(11, "disconnect");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	put(g, r);
	expect_done(g, 11, "no-device");
	r = req(12, "device-set");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_bool(r, "reconnect", true);
	put(g, r);
	expect_done(g, 12, "no-device");
	r = req(13, "refresh");
	nvlist_add_string(r, "reason", "adapters");
	put(g, r);
	expect_done(g, 13, "ok");
	r = req(14, "adapter-set");
	nvlist_add_bool(r, "on", true);
	put(g, r);
	expect_done(g, 14, "ok");
	/* The other, in other groups: refused. */
	put(o, req(5, "scan"));
	expect_done(o, 5, "not-permitted");
	r = req(7, "forget");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	put(o, r);
	expect_done(o, 7, "not-permitted");
	r = req(8, "device-set");
	nvlist_add_string(r, "device", "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1");
	nvlist_add_bool(r, "reconnect", true);
	put(o, r);
	expect_done(o, 8, "not-permitted");
	r = req(9, "adapter-set");
	nvlist_add_string(r, "name", "Mine");
	put(o, r);
	expect_done(o, 9, "not-permitted");
	r = req(10, "refresh");
	nvlist_add_string(r, "reason", "adapters");
	put(o, r);
	expect_done(o, 10, "not-permitted");
	put(o, req(11, "adapters"));
	expect_done(o, 11, "ok");
	ATF_CHECK_EQ(1, fake.nscan);
	close(g);
	close(o);
	teardown();
}

/* Test 4: a user in 20 groups; the kernel passes on 16 (K12, K47). */
ATF_TC_WITHOUT_HEAD(many_groups);
ATF_TC_BODY(many_groups, tc)
{
	gid_t gs[XU_NGROUPS];
	int i, listed, cut, first;

	setup();
	/* Listed: a low number, among the first 16 in ascending order. */
	gs[0] = 1001;
	gs[1] = GROUP;
	for (i = 2; i < XU_NGROUPS; i++)
		gs[i] = 100 + i;
	listed = conn_groups(1001, gs, XU_NGROUPS);
	expect_level(listed, "control");
	/* Cut off: the 16 that came are all lower, or others. */
	for (i = 1; i < XU_NGROUPS; i++)
		gs[i] = 1 + i;
	cut = conn_groups(1001, gs, XU_NGROUPS);
	expect_level(cut, "view");
	/* After newgrp bluetooth: the effective group, always first. */
	gs[0] = GROUP;
	first = conn_groups(1001, gs, XU_NGROUPS);
	expect_level(first, "control");
	close(listed);
	close(cut);
	close(first);
	teardown();
}

/* Section 9: of 64 places, the last 16 are kept for Control. */
ATF_TC_WITHOUT_HEAD(kept_for_control);
ATF_TC_BODY(kept_for_control, tc)
{
	static const gid_t member[] = { 1001, GROUP };
	int fds[CLIENTS_MAX + 1], n, extra;
	char b;

	setup();
	for (n = 0; n < CLIENTS_MAX - CLIENTS_CONTROL_KEPT; n++) {
		fds[n] = conn(1000 + n);
		expect_level(fds[n], "view");
	}
	/* One more View client: closed at once. */
	extra = conn(1999);
	ATF_CHECK_EQ(0, recv(extra, &b, 1, MSG_DONTWAIT));
	close(extra);
	/* Control clients still come in, up to 64. */
	for (; n < CLIENTS_MAX; n++) {
		fds[n] = (n % 2 == 0) ? conn(0) :
		    conn_groups(1001, member, nitems(member));
		expect_level(fds[n], "control");
	}
	/* Then nobody, root included. */
	extra = conn(0);
	ATF_CHECK_EQ(0, recv(extra, &b, 1, MSG_DONTWAIT));
	close(extra);
	/* A place freed: View again only below the 48. */
	close(fds[0]);
	turn();
	extra = conn(1998);
	ATF_CHECK_EQ(0, recv(extra, &b, 1, MSG_DONTWAIT));
	close(extra);
	for (n = 1; n < CLIENTS_MAX; n++)
		close(fds[n]);
	teardown();
}

/* No group bluetooth: root only, whatever the groups say. */
ATF_TC_WITHOUT_HEAD(no_group);
ATF_TC_BODY(no_group, tc)
{
	static const gid_t member[] = { 1001, GROUP };
	int g, a;

	setup_gid = CLIENT_NO_GROUP;
	setup();
	g = conn_groups(1001, member, nitems(member));
	a = conn(0);
	expect_level(g, "view");
	expect_level(a, "control");
	close(g);
	close(a);
	teardown();
}


/* A device found by inquiry (task G2a): transport, class, its kind. */
ATF_TC_WITHOUT_HEAD(found_classic);
ATF_TC_BODY(found_classic, tc)
{
	struct engine_event e;
	nvlist_t *m;
	int a;

	setup();
	ev_done(fake.classic_start_req, 0);
	turn();
	a = conn(0);
	hello(a);
	put(a, req(2, "scan"));
	turn();
	ATF_CHECK_EQ(1, fake.nclassic_scan);
	ev_done(fake.scan_req, 0);
	ev_done(fake.classic_scan_req, 0);
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_FOUND;
	e.found.classic = true;
	e.found.has_class = true;
	e.found.class_of_device = 0x240404;
	e.found.addr[0] = 0x77;
	e.found.addr[5] = 0x10;
	e.found.rssi = -60;
	e.found.name_len = 9;
	memcpy(e.found.name, "UE BOOM 2", 9);
	fake_event(&e);
	turn();
	/* The scan's reply and the found event, in either order. */
	while ((m = get(a)) != NULL && !(nvlist_exists_string(m, "event") &&
	    strcmp(nvlist_get_string(m, "event"), "found") == 0))
		nvlist_destroy(m);
	if (m != NULL) {
		ATF_CHECK_STREQ("UE BOOM 2", nvlist_get_string(m, "name"));
		ATF_CHECK_STREQ("headset", nvlist_get_string(m, "kind"));
		ATF_CHECK_STREQ("classic", nvlist_get_string(m, "transport"));
		ATF_CHECK_EQ(0x240404, nvlist_get_number(m, "class"));
		ATF_CHECK_STREQ("10:00:00:00:00:77",
		    nvlist_get_string(m, "address"));
		nvlist_destroy(m);
	} else
		ATF_CHECK_MSG(false, "no found event");
	teardown();
}

/*
 * The names in the found events waiting for fd, as "|a|b|"; with want,
 * that device's ID into id.
 */
static void
found_names(int fd, char *out, size_t size, const char *want, char *id,
    size_t idsize)
{
	nvlist_t *m;

	(void)strlcpy(out, "|", size);
	while ((m = get(fd)) != NULL) {
		if (nvlist_exists_string(m, "event") &&
		    strcmp(nvlist_get_string(m, "event"), "found") == 0) {
			(void)strlcat(out, nvlist_get_string(m, "name"), size);
			(void)strlcat(out, "|", size);
			if (want != NULL && strcmp(want,
			    nvlist_get_string(m, "name")) == 0)
				(void)strlcpy(id, nvlist_get_string(m,
				    "device"), idsize);
		}
		nvlist_destroy(m);
	}
}

/*
 * scan and pair with a transport (K540): scans filtered, one scan for
 * all; a pair refused for a transport the device was not found by; a
 * word not known refused.
 */
ATF_TC_WITHOUT_HEAD(transport);
ATF_TC_BODY(transport, tc)
{
	struct engine_event e;
	nvlist_t *r;
	char names[128], cid[64];
	int a, b, c;

	setup();
	ev_done(fake.classic_start_req, 0);
	turn();
	a = conn(0);
	b = conn(0);
	c = conn(0);
	hello(a);
	hello(b);
	hello(c);
	r = req(2, "scan");
	nvlist_add_string(r, "transport", "bluetooth");
	put(a, r);
	expect_done(a, 2, "bad-request");
	r = req(2, "scan");
	nvlist_add_string(r, "transport", "classic");
	put(a, r);
	r = req(2, "scan");
	nvlist_add_string(r, "transport", "le");
	put(b, r);
	put(c, req(2, "scan"));
	turn();
	/* Both engines scan, once. */
	ATF_CHECK_EQ(1, fake.nscan);
	ATF_CHECK_EQ(1, fake.nclassic_scan);
	ev_done(fake.scan_req, 0);
	ev_done(fake.classic_scan_req, 0);
	ev_found(0x55, "Mouse", 5, 0x03c2);
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_FOUND;
	e.found.classic = true;
	e.found.has_class = true;
	e.found.class_of_device = 0x240404;
	e.found.addr[0] = 0x77;
	e.found.addr[5] = 0x10;
	e.found.rssi = -60;
	e.found.name_len = 7;
	memcpy(e.found.name, "Speaker", 7);
	fake_event(&e);
	turn();
	found_names(a, names, sizeof(names), NULL, NULL, 0);
	ATF_CHECK_STREQ("|Speaker|", names);
	found_names(b, names, sizeof(names), NULL, NULL, 0);
	ATF_CHECK_STREQ("|Mouse|", names);
	cid[0] = '\0';
	found_names(c, names, sizeof(names), "Speaker", cid, sizeof(cid));
	ATF_CHECK(strstr(names, "|Mouse|") != NULL);
	ATF_CHECK(strstr(names, "|Speaker|") != NULL);
	ATF_REQUIRE(cid[0] != '\0');
	r = req(4, "pair");
	nvlist_add_string(r, "device", cid);
	nvlist_add_bool(r, "can-show", true);
	nvlist_add_bool(r, "can-enter", true);
	nvlist_add_string(r, "transport", "classik");
	put(c, r);
	expect_done(c, 4, "bad-request");
	r = req(4, "pair");
	nvlist_add_string(r, "device", cid);
	nvlist_add_bool(r, "can-show", true);
	nvlist_add_bool(r, "can-enter", true);
	nvlist_add_string(r, "transport", "le");
	put(c, r);
	expect_done(c, 4, "wrong-transport");
	ATF_CHECK_EQ(0, fake.npair);
	ATF_CHECK_EQ(0, fake.nclassic_pair);
	r = req(4, "pair");
	nvlist_add_string(r, "device", cid);
	nvlist_add_bool(r, "can-show", true);
	nvlist_add_bool(r, "can-enter", true);
	nvlist_add_string(r, "transport", "classic");
	put(c, r);
	turn();
	ATF_CHECK_EQ(1, fake.nclassic_pair);
	teardown();
}

/*
 * G14: pair-incoming, its seconds checked; the device's incoming
 * question with its name and address, answered; the reply.
 */
ATF_TC_WITHOUT_HEAD(pair_incoming);
ATF_TC_BODY(pair_incoming, tc)
{
	struct engine_event e;
	nvlist_t *r, *m;
	int a;

	setup();
	ev_done(fake.classic_start_req, 0);
	turn();
	a = conn(0);
	hello(a);
	r = req(3, "pair-incoming");
	nvlist_add_number(r, "seconds", 30);
	nvlist_add_bool(r, "can-show", true);
	nvlist_add_bool(r, "can-enter", false);
	put(a, r);
	expect_done(a, 3, "bad-request");
	r = req(3, "pair-incoming");
	nvlist_add_number(r, "seconds", 45);
	nvlist_add_bool(r, "can-show", true);
	put(a, r);
	expect_done(a, 3, "bad-request");	/* can-enter missing */
	ATF_CHECK_EQ(0, fake.nclassic_incoming);
	r = req(3, "pair-incoming");
	nvlist_add_number(r, "seconds", 45);
	nvlist_add_bool(r, "can-show", true);
	nvlist_add_bool(r, "can-enter", false);
	put(a, r);
	turn();
	ATF_CHECK_EQ(1, fake.nclassic_incoming);
	ATF_CHECK_EQ(45, fake.classic_incoming_seconds);
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_PAIR_FROM;
	e.req = fake.classic_pair_req;
	e.found.classic = true;
	e.found.addr[0] = 0x61;
	e.found.rssi = 127;
	fake_event(&e);
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_FOUND;
	e.found.classic = true;
	e.found.addr[0] = 0x61;
	e.found.rssi = 127;
	e.found.name_len = 5;
	memcpy(e.found.name, "Phone", 5);
	fake_event(&e);
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_QUESTION;
	e.req = fake.classic_pair_req;
	e.question = ENGINE_Q_INCOMING;
	e.seconds = 25;
	fake_event(&e);
	turn();
	while ((m = get(a)) != NULL && !nvlist_exists_string(m, "kind"))
		nvlist_destroy(m);
	if (m != NULL) {
		ATF_CHECK_STREQ("question", nvlist_get_string(m, "event"));
		ATF_CHECK_EQ(3, nvlist_get_number(m, "id"));
		ATF_CHECK_STREQ("incoming", nvlist_get_string(m, "kind"));
		ATF_CHECK(!nvlist_exists_string(m, "code"));
		ATF_CHECK_STREQ("Phone", nvlist_get_string(m, "name"));
		ATF_CHECK(nvlist_exists_string(m, "address"));
		ATF_CHECK_EQ(25, nvlist_get_number(m, "seconds"));
		nvlist_destroy(m);
	} else
		ATF_CHECK_MSG(false, "no question");
	r = req(4, "answer");
	nvlist_add_number(r, "request", 3);
	nvlist_add_bool(r, "accept", true);
	put(a, r);
	expect_done(a, 4, "ok");
	ATF_CHECK_EQ(1, fake.nclassic_answer);
	ATF_CHECK(fake.classic_answer_yes);
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_KEYS;
	e.req = fake.classic_pair_req;
	e.keys.has_link = true;
	memset(e.keys.link, 0x5a, ENGINE_KEY_SIZE);
	e.keys.link_type = 0x08;
	fake_event(&e);
	ev_done(fake.classic_pair_req, 0);
	expect_done(a, 3, "ok");
	teardown();
}

/*
 * G2b2c: a Classic device's compare question, as "compare" with the
 * number as six digits; the answers yes and no, and wrong ones.  With
 * F8, test 8 for the Classic questions: compare answered yes and no,
 * ignored and cancelled; enter-pin cancelled (the rest in questions).
 */
ATF_TC_WITHOUT_HEAD(pair_compare);
ATF_TC_BODY(pair_compare, tc)
{
	struct engine_event e;
	nvlist_t *r, *m;
	char id[64];
	int a, i;

	setup();
	ev_done(fake.classic_start_req, 0);
	turn();
	a = conn(0);
	hello(a);
	put(a, req(2, "scan"));
	turn();
	ev_done(fake.scan_req, 0);
	ev_done(fake.classic_scan_req, 0);
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_FOUND;
	e.found.classic = true;
	e.found.has_class = true;
	e.found.class_of_device = 0x5a020c;	/* a phone */
	e.found.addr[0] = 0x79;
	e.found.rssi = -60;
	fake_event(&e);
	turn();
	while ((m = get(a)) != NULL && !(nvlist_exists_string(m, "event") &&
	    strcmp(nvlist_get_string(m, "event"), "found") == 0))
		nvlist_destroy(m);
	ATF_REQUIRE(m != NULL);
	strlcpy(id, nvlist_get_string(m, "device"), sizeof(id));
	nvlist_destroy(m);
	for (i = 0; i < 4; i++) {
		r = req(3, "pair");
		nvlist_add_string(r, "device", id);
		nvlist_add_bool(r, "can-show", true);
		nvlist_add_bool(r, "can-enter", false);
		put(a, r);
		turn();
		ATF_CHECK_EQ(i + 1, fake.nclassic_pair);
		ATF_CHECK(fake.classic_pair_can_show);
		memset(&e, 0, sizeof(e));
		e.kind = ENGINE_QUESTION;
		e.req = fake.classic_pair_req;
		e.dev = fake.classic_pair_dev;
		e.question = ENGINE_Q_COMPARE;
		e.code = 4217;
		e.seconds = 25;
		fake_event(&e);
		turn();
		while ((m = get(a)) != NULL &&
		    !nvlist_exists_string(m, "kind"))
			nvlist_destroy(m);	/* the scan's end */
		if (m != NULL) {
			ATF_CHECK_STREQ("question",
			    nvlist_get_string(m, "event"));
			ATF_CHECK_EQ(3, nvlist_get_number(m, "id"));
			ATF_CHECK_STREQ("compare",
			    nvlist_get_string(m, "kind"));
			ATF_CHECK_STREQ("004217",
			    nvlist_get_string(m, "code"));
			ATF_CHECK_EQ(25, nvlist_get_number(m, "seconds"));
			nvlist_destroy(m);
		} else
			ATF_CHECK_MSG(false, "no question");
		if (i == 2) {
			/* Ignored: the engine's time runs out. */
			ev_done(fake.classic_pair_req, ETIMEDOUT);
			expect_done(a, 3, "timed-out");
			ATF_CHECK_EQ(2, fake.nclassic_answer);
			continue;
		}
		if (i == 3) {
			/* Cancelled by the client. */
			r = req(4, "cancel");
			nvlist_add_number(r, "request", 3);
			put(a, r);
			expect_done(a, 4, "ok");
			ATF_CHECK_EQ(1, fake.nclassic_cancel);
			ev_done(fake.classic_pair_req, ECANCELED);
			expect_done(a, 3, "cancelled");
			ATF_CHECK_EQ(2, fake.nclassic_answer);
			continue;
		}
		/* Both, or neither: refused. */
		r = req(4, "answer");
		nvlist_add_number(r, "request", 3);
		nvlist_add_bool(r, "accept", true);
		nvlist_add_string(r, "code", "1234");
		put(a, r);
		expect_done(a, 4, "bad-request");
		r = req(5, "answer");
		nvlist_add_number(r, "request", 3);
		put(a, r);
		expect_done(a, 5, "bad-request");
		r = req(6, "answer");
		nvlist_add_number(r, "request", 3);
		nvlist_add_bool(r, "accept", i == 0);
		put(a, r);
		expect_done(a, 6, "ok");
		ATF_CHECK_EQ(i + 1, fake.nclassic_answer);
		ATF_CHECK_EQ(i == 0, fake.classic_answer_yes);
		ATF_CHECK_EQ(0, fake.nclassic_pin);	/* not a PIN */
		ev_done(fake.classic_pair_req, EAUTH);
		expect_done(a, 3, "rejected");
	}
	/* enter-pin, cancelled. */
	r = req(5, "pair");
	nvlist_add_string(r, "device", id);
	nvlist_add_bool(r, "can-show", true);
	nvlist_add_bool(r, "can-enter", true);
	put(a, r);
	turn();
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_QUESTION;
	e.req = fake.classic_pair_req;
	e.dev = fake.classic_pair_dev;
	e.question = ENGINE_Q_ENTER_PIN;
	e.seconds = 25;
	fake_event(&e);
	turn();
	if ((m = get(a)) != NULL) {
		ATF_CHECK_STREQ("enter-pin", nvlist_get_string(m, "kind"));
		nvlist_destroy(m);
	} else
		ATF_CHECK_MSG(false, "no question");
	r = req(6, "cancel");
	nvlist_add_number(r, "request", 5);
	put(a, r);
	expect_done(a, 6, "ok");
	ATF_CHECK_EQ(2, fake.nclassic_cancel);
	ev_done(fake.classic_pair_req, ECANCELED);
	expect_done(a, 5, "cancelled");
	ATF_CHECK_EQ(0, fake.nclassic_pin);
	close(a);
	teardown();
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, found_classic);
	ATF_TP_ADD_TC(tp, transport);
	ATF_TP_ADD_TC(tp, pair_compare);
	ATF_TP_ADD_TC(tp, pair_incoming);
	ATF_TP_ADD_TC(tp, levels);
	ATF_TP_ADD_TC(tp, devices);
	ATF_TP_ADD_TC(tp, device_requests);
	ATF_TP_ADD_TC(tp, gatt_requests);
	ATF_TP_ADD_TC(tp, gatt_watch);
	ATF_TP_ADD_TC(tp, gatt_changed);
	ATF_TP_ADD_TC(tp, gatt_changed_not_dropped);
	ATF_TP_ADD_TC(tp, gatt_values_lost);
	ATF_TP_ADD_TC(tp, adapter_requests);
	ATF_TP_ADD_TC(tp, scanning);
	ATF_TP_ADD_TC(tp, client_gone);
	ATF_TP_ADD_TC(tp, questions);
	ATF_TP_ADD_TC(tp, watching);
	ATF_TP_ADD_TC(tp, pair_warnings);
	ATF_TP_ADD_TC(tp, pieces);
	ATF_TP_ADD_TC(tp, damaged);
	ATF_TP_ADD_TC(tp, slow_client);
	ATF_TP_ADD_TC(tp, replies_unread);
	ATF_TP_ADD_TC(tp, descriptors);
	ATF_TP_ADD_TC(tp, names);
	ATF_TP_ADD_TC(tp, group_control);
	ATF_TP_ADD_TC(tp, many_groups);
	ATF_TP_ADD_TC(tp, kept_for_control);
	ATF_TP_ADD_TC(tp, no_group);
	return (atf_no_error());
}
