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
 * A libFuzzer target for what clients send bluetoothd (task H2g, D556):
 * client.c and the daemon run as client_test runs them, with fake_le.c's
 * engine recording every call, and clients connect to a socket in a work
 * folder, the environment's FUZZ_WORK, where the store is too, emptied
 * after each input.  Requests are those of docs/client.md section 5,
 * with keys of the types client.c's table gives.
 *
 * Input: an octet whose bit 0 preloads one known device, then records,
 * each starting with an octet s, by s modulo 8:
 *   0	a client connects, by the next octet modulo 4: root; a member of
 *	the group bluetooth (Control); another user (View); a user in 16
 *	groups, none bluetooth (View).  Four at most.
 *   1, 6, 7  a request built by the target: the client (modulo 4), the
 *	op (modulo 20; 19 is a name from the input), the id (0: none),
 *	which of the op's keys are there (bits), which of them have the
 *	wrong type (bits), the values, then flags: bit 0 an unknown key,
 *	bit 1 sent in two pieces, bit 2 sent without its end (MSG_EOR)
 *   2	raw bytes: the client, a length (two octets, modulo 9000), bytes
 *   3	an engine event, by the next octet modulo 8: found; done (of one
 *	of the requests the fake engine was given); a question; keys; an
 *	agreement asked; connected; disconnected; secured
 *   4	the client (modulo 4) and, modulo 4: its replies read now; it
 *	stops reading; it reads again; it closes
 *   5	the clock moved on by the next octet in seconds, and the daemon's
 *	check run
 * A value: a number is an octet s, then, if s < 0xc0 or no number has
 * been seen, four octets; else a number seen in a message (a request's
 * id, a generation).  A string likewise: if s < 0xc0 or no device has
 * been seen, s modulo 64 octets; else a device ID seen.  A bool is an
 * octet's bit 0; binary, an octet's length modulo 64, then the octets.
 *
 * abort() (a finding) if: a request from a View client makes a call on
 * the engine or changes the store; a client gets a reply to an id it
 * has no request with, or, at the end, once it has cancelled each of
 * its requests still open (a scan lasts until then, docs/client.md
 * section 5), every engine request has ended and the clock has gone on
 * hours, lacks one; a reading client
 * has more than CLIENT_REQUESTS_MAX unanswered; a message from
 * bluetoothd does not unpack or is longer than CLIENT_OUT_MAX; a name
 * or alias in one is not valid UTF-8, holds a control character or is
 * longer than CLIENT_NAME_MAX; an allocation or a descriptor is left
 * after clients_free() and daemon_free().  A client whose messages run
 * together (no end, or raw bytes) is not checked for replies.
 */

#include <sys/param.h>
#include <sys/nv.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/ucred.h>
#include <sys/un.h>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wchar.h>
#include <xlocale.h>

#include "client.h"
#include "clock.h"
#include "daemon.h"
#include "device_store.h"
#include "engine.h"
#include "fake_le.h"
#include "fuzz_adapter.h"
#include "hid.h"

#define	DIR_NAME	"001122aabbcc"	/* fake_le.c's adapter */
#define	GROUP		28		/* the group bluetooth, here */
#define	NCL		4
#define	NIDS		64
#define	POOL		8
#define	RAW_MAX		9000

int	LLVMFuzzerInitialize(int *argc, char ***argv);
int	LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

enum type { T_NUM, T_STR, T_BOOL, T_BIN };

static const struct {
	const char	*name;
	struct { const char *key; enum type type; } keys[5];
} OPS[19] = {
	{ "hello", { { "version", T_NUM } } },
	{ "adapters", { { "from", T_NUM } } },
	{ "devices", { { "adapter", T_STR }, { "from", T_NUM } } },
	{ "watch", { { "on", T_BOOL } } },
	{ "adapter-set", { { "adapter", T_STR }, { "on", T_BOOL },
	    { "name", T_STR }, { "ssp", T_BOOL } } },
	{ "refresh", { { "reason", T_STR } } },
	{ "scan", { { "adapter", T_STR }, { "transport", T_STR } } },
	{ "connect", { { "device", T_STR } } },
	{ "disconnect", { { "device", T_STR } } },
	{ "device-set", { { "device", T_STR }, { "alias", T_STR },
	    { "reconnect", T_BOOL } } },
	{ "forget", { { "device", T_STR } } },
	{ "cancel", { { "request", T_NUM } } },
	{ "pair", { { "device", T_STR }, { "can-show", T_BOOL },
	    { "can-enter", T_BOOL }, { "agreed", T_BOOL },
	    { "transport", T_STR } } },
	{ "pair-incoming", { { "adapter", T_STR }, { "seconds", T_NUM },
	    { "can-show", T_BOOL }, { "can-enter", T_BOOL } } },
	{ "answer", { { "request", T_NUM }, { "accept", T_BOOL },
	    { "code", T_STR } } },
	{ "gatt-list", { { "device", T_STR }, { "from", T_NUM } } },
	{ "gatt-read", { { "device", T_STR }, { "generation", T_NUM },
	    { "handle", T_NUM } } },
	{ "gatt-write", { { "device", T_STR }, { "generation", T_NUM },
	    { "handle", T_NUM }, { "value", T_BIN },
	    { "response", T_BOOL } } },
	{ "gatt-watch", { { "device", T_STR }, { "generation", T_NUM },
	    { "handle", T_NUM }, { "on", T_BOOL } } },
};

struct cl {
	int		fd;		/* -1: none */
	bool		view, reading, tracked;
	int		nids;
	uint64_t	ids[NIDS];	/* unanswered, repeats allowed */
};

static char		 work[PATH_MAX], sock_path[PATH_MAX], dir_path[PATH_MAX];
static locale_t		 utf8;
static struct clients	*C;
static struct daemon	*D;
static int		 lfd = -1, storefd = -1;
static struct cl	 cls[NCL];
static uid_t		 next_uid;
static gid_t		 next_groups[XU_NGROUPS];
static int		 next_ngroups;
static time_t		 now_s;
static uint64_t		 numpool[POOL];
static char		 devpool[POOL][2 * DAEMON_ID_SIZE + 1];
static int		 nnum, ndev, queued;

/* No hcsecd files (task G12). */
static int
no_hcsecd(void **conf, size_t *clen, void **keys, size_t *klen)
{
	*conf = *keys = NULL;
	*clen = *klen = 0;
	return (0);
}

static int
fake_cred(int fd __unused, struct xucred *xu)
{
	memset(xu, 0, sizeof(*xu));
	xu->cr_version = XUCRED_VERSION;
	xu->cr_uid = next_uid;
	xu->cr_ngroups = next_ngroups;
	memcpy(xu->cr_groups, next_groups, sizeof(gid_t) * next_ngroups);
	return (0);
}

static time_t
fclock_s(void)
{
	return (now_s);
}

static uint64_t
fclock_ms(void)
{
	return ((uint64_t)now_s * 1000);
}

static int
no_hid(int *fd __unused)
{
	return (ENXIO);
}

static void
turn(void)
{
	int i;

	for (i = 0; i < 8; i++) {
		clients_run(C);
		daemon_run(D);
	}
	queued = 0;
}

static void
event(const struct engine_event *e)
{
	if (queued >= 128)
		turn();
	fake_event(e);
	queued++;
}

/* --- Checking what bluetoothd sends --- */

static void
name_ok(const char *s)
{
	mbstate_t st;
	size_t len = strlen(s), n;
	wchar_t wc;

	if (len > CLIENT_NAME_MAX)
		abort();
	memset(&st, 0, sizeof(st));
	while (len > 0) {
		n = mbrtowc_l(&wc, s, len, &st, utf8);
		if (n == (size_t)-1 || n == (size_t)-2 || n == 0)
			abort();
		if (wc < 0x20 || wc == 0x7f || (wc >= 0x80 && wc <= 0x9f))
			abort();
		s += n;
		len -= n;
	}
}

static void
pool_num(uint64_t v)
{
	numpool[nnum % POOL] = v;
	nnum++;
}

static void
pool_dev(const char *s)
{
	if (strlen(s) != 2 * DAEMON_ID_SIZE)
		return;
	strlcpy(devpool[ndev % POOL], s, sizeof(devpool[0]));
	ndev++;
}

static void
walk(const nvlist_t *nvl, bool question)
{
	const nvlist_t *const *a;
	const char *k;
	void *cookie = NULL;
	size_t i, n;
	int t;

	while ((k = nvlist_next(nvl, &t, &cookie)) != NULL) {
		if (t == NV_TYPE_STRING) {
			if (strcmp(k, "name") == 0 || strcmp(k, "alias") == 0)
				name_ok(nvlist_get_string(nvl, k));
			else if (strcmp(k, "device") == 0)
				pool_dev(nvlist_get_string(nvl, k));
		} else if (t == NV_TYPE_NUMBER) {
			if (strcmp(k, "generation") == 0 ||
			    strcmp(k, "request") == 0 ||
			    (question && strcmp(k, "id") == 0))
				pool_num(nvlist_get_number(nvl, k));
		} else if (t == NV_TYPE_NVLIST)
			walk(nvlist_get_nvlist(nvl, k), false);
		else if (t == NV_TYPE_NVLIST_ARRAY) {
			a = nvlist_get_nvlist_array(nvl, k, &n);
			for (i = 0; i < n; i++)
				walk(a[i], false);
		}
	}
}

static void
id_add(struct cl *c, uint64_t id)
{
	if (c->nids == NIDS)
		c->tracked = false;
	else
		c->ids[c->nids++] = id;
}

static void
answered(struct cl *c, uint64_t id)
{
	int i;

	if (!c->tracked)
		return;
	for (i = 0; i < c->nids; i++)
		if (c->ids[i] == id) {
			c->ids[i] = c->ids[--c->nids];
			return;
		}
	abort();		/* a reply to no request of this client's */
}

static void
cl_close(struct cl *c)
{
	if (c->fd >= 0)
		close(c->fd);
	c->fd = -1;
}

/* Every whole message waiting for c, checked. */
static void
drain(struct cl *c)
{
	static uint8_t buf[CLIENT_OUT_MAX + 1];
	struct msghdr mh;
	struct iovec iov;
	nvlist_t *m;
	size_t len = 0;
	ssize_t n;

	while (c->fd >= 0) {
		memset(&mh, 0, sizeof(mh));
		iov.iov_base = buf + len;
		iov.iov_len = sizeof(buf) - len;
		mh.msg_iov = &iov;
		mh.msg_iovlen = 1;
		if ((n = recvmsg(c->fd, &mh, MSG_DONTWAIT)) < 0) {
			if (errno != EAGAIN)
				cl_close(c);
			if (len != 0)
				abort();	/* a message without its end */
			return;
		}
		if (n == 0) {			/* closed by bluetoothd */
			cl_close(c);
			return;
		}
		len += (size_t)n;
		if (len > CLIENT_OUT_MAX)
			abort();
		if ((mh.msg_flags & MSG_EOR) == 0)
			continue;
		if ((m = nvlist_unpack(buf, len, 0)) == NULL)
			abort();
		len = 0;
		if (nvlist_exists_string(m, "event"))
			walk(m, strcmp(nvlist_get_string(m, "event"),
			    "question") == 0);
		else {
			walk(m, false);
			answered(c, nvlist_exists_number(m, "id") ?
			    nvlist_get_number(m, "id") : 0);
		}
		nvlist_destroy(m);
	}
}

static void
drain_all(void)
{
	int i;

	for (i = 0; i < NCL; i++)
		if (cls[i].fd >= 0 && cls[i].reading) {
			drain(&cls[i]);
			if (cls[i].tracked &&
			    cls[i].nids > CLIENT_REQUESTS_MAX)
				abort();
		}
}

/* --- What a View client must not change --- */

struct seen {
	int		counts[28];
	uint64_t	store;
};

static uint64_t
store_hash(void)
{
	struct dirent *de;
	uint64_t h = 14695981039346656037ULL;	/* FNV-1a, 64 bits */
	uint8_t b[512];
	ssize_t n;
	size_t i;
	DIR *dir;
	int fd;

	if ((dir = opendir(dir_path)) == NULL)
		return (h);
	while ((de = readdir(dir)) != NULL) {
		for (i = 0; de->d_name[i] != '\0'; i++)
			h = (h ^ (uint8_t)de->d_name[i]) * 1099511628211ULL;
		if ((fd = openat(dirfd(dir), de->d_name, O_RDONLY)) < 0)
			continue;
		while ((n = read(fd, b, sizeof(b))) > 0)
			for (i = 0; i < (size_t)n; i++)
				h = (h ^ b[i]) * 1099511628211ULL;
		close(fd);
	}
	closedir(dir);
	return (h);
}

static void
seen_now(struct seen *s)
{
	int i = 0;

	memset(s, 0, sizeof(*s));
#define	K(f)	s->counts[i++] = fake.f
	K(nreconnect); K(nlist); K(nscan); K(npair); K(nanswer);
	K(ncancel); K(nconnect); K(ndisconnect); K(nsend); K(ncache_set);
	K(nclassic_scan); K(nclassic_pair); K(nclassic_answer);
	K(nclassic_pin); K(nclassic_cancel); K(nclassic_keys);
	K(nclassic_send); K(nclassic_ask); K(nclassic_connect);
	K(nclassic_disconnect); K(nclassic_unplug); K(nclassic_sdp_set);
	K(ngatt_list); K(ngatt_read); K(ngatt_write); K(ngatt_watch_on);
	K(ngatt_watch_off);
#undef K
	s->store = store_hash();
}

/* --- Clients and their requests --- */

static void
connect_client(uint8_t lv)
{
	static const gid_t member[2] = { 1001, GROUP };
	struct sockaddr_un sun;
	struct cl *c = NULL;
	int i;

	for (i = 0; i < NCL && c == NULL; i++)
		if (cls[i].fd < 0)
			c = &cls[i];
	if (c == NULL)
		return;
	switch (lv % 4) {
	case 0:
		next_uid = 0;
		next_ngroups = 1;
		next_groups[0] = 0;
		break;
	case 1:
		next_uid = 1001;
		next_ngroups = 2;
		memcpy(next_groups, member, sizeof(member));
		break;
	case 2:
		next_uid = 1002;
		next_ngroups = 1;
		next_groups[0] = 1002;
		break;
	default:
		next_uid = 1003;
		next_ngroups = XU_NGROUPS;
		for (i = 0; i < XU_NGROUPS; i++)
			next_groups[i] = (gid_t)(100 + i);
		break;
	}
	memset(c, 0, sizeof(*c));
	c->view = lv % 4 >= 2;
	c->reading = c->tracked = true;
	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_UNIX;
	strlcpy(sun.sun_path, sock_path, sizeof(sun.sun_path));
	if ((c->fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK,
	    0)) < 0)
		abort();
	if (connect(c->fd, (struct sockaddr *)&sun, sizeof(sun)) != 0)
		abort();
	turn();
}

static uint64_t
get_num(struct fa_in *in)
{
	uint8_t s, b[4] = { 0 };

	if (!fa_get(in, &s))
		return (0);
	if (s >= 0xc0 && nnum > 0)
		return (numpool[s % MIN(nnum, POOL)]);
	(void)fa_take(in, b, 4);
	return ((uint64_t)b[0] << 24 | (uint64_t)b[1] << 16 |
	    (uint64_t)b[2] << 8 | b[3]);
}

static void
get_str(struct fa_in *in, char *out, size_t max)
{
	uint8_t s = 0;
	size_t n;

	(void)fa_get(in, &s);
	if (s >= 0xc0 && ndev > 0) {
		strlcpy(out, devpool[s % MIN(ndev, POOL)], max);
		return;
	}
	n = fa_take(in, (uint8_t *)out, MIN((size_t)(s % 64), max - 1));
	out[n] = '\0';
}

static void
add_value(struct fa_in *in, nvlist_t *nvl, const char *key, enum type t)
{
	uint8_t b[64], s = 0;
	char str[65];
	size_t n;

	switch (t) {
	case T_NUM:
		nvlist_add_number(nvl, key, get_num(in));
		break;
	case T_STR:
		get_str(in, str, sizeof(str));
		nvlist_add_string(nvl, key, str);
		break;
	case T_BOOL:
		(void)fa_get(in, &s);
		nvlist_add_bool(nvl, key, (s & 1) != 0);
		break;
	case T_BIN:
		(void)fa_get(in, &s);
		/* libnv takes no empty binary: left out, as a client must */
		if ((n = fa_take(in, b, s % 64)) > 0)
			nvlist_add_binary(nvl, key, b, n);
		break;
	}
}

/*
 * Sends buf to c: whole, in two pieces, or without its end.  False if
 * the socket would not take it.
 */
static bool
send_msg(struct cl *c, const void *buf, size_t len, uint8_t fl)
{
	size_t half = len / 2;

	if ((fl & 4) != 0) {
		c->tracked = false;
		return (send(c->fd, buf, len, MSG_DONTWAIT) == (ssize_t)len);
	}
	if ((fl & 2) != 0 && half > 0) {
		if (send(c->fd, buf, half, MSG_DONTWAIT) != (ssize_t)half) {
			c->tracked = false;
			return (false);
		}
		buf = (const uint8_t *)buf + half;
		len -= half;
	}
	if (send(c->fd, buf, len, MSG_EOR | MSG_DONTWAIT) != (ssize_t)len) {
		if ((fl & 2) != 0)
			c->tracked = false;
		return (false);
	}
	return (true);
}

/* The id bluetoothd is to answer a message with, as client.c reads it. */
static uint64_t
reply_id(const void *buf, size_t len)
{
	nvlist_t *nvl;
	uint64_t id = 0;

	if (len > CLIENT_IN_MAX ||
	    (nvl = nvlist_unpack(buf, len, 0)) == NULL)
		return (0);
	if (nvlist_exists_number(nvl, "id") &&
	    nvlist_exists_string(nvl, "op"))
		id = nvlist_get_number(nvl, "id");
	nvlist_destroy(nvl);
	return (id);
}

/* Sends a message from c, checking a View client changes nothing. */
static void
from_client(struct cl *c, const void *buf, size_t len, uint8_t fl)
{
	struct seen before, after;
	bool view = c->view;

	if (view)
		seen_now(&before);
	if (len > CLIENT_IN_MAX)
		c->tracked = false;	/* closed, or cut: either may do */
	if (send_msg(c, buf, len, fl) && c->tracked)
		id_add(c, reply_id(buf, len));
	turn();
	if (view) {
		seen_now(&after);
		if (memcmp(&before, &after, sizeof(before)) != 0)
			abort();
	}
}

static void
built(struct fa_in *in)
{
	uint8_t ci = 0, o = 0, idb = 0, km = 0, tm = 0, fl = 0;
	char name[65];
	nvlist_t *nvl;
	struct cl *c;
	size_t len;
	void *buf;
	int i;

	(void)fa_get(in, &ci);
	(void)fa_get(in, &o);
	(void)fa_get(in, &idb);
	(void)fa_get(in, &km);
	(void)fa_get(in, &tm);
	c = &cls[ci % NCL];
	o %= 20;
	nvl = nvlist_create(0);
	if (idb != 0)
		nvlist_add_number(nvl, "id", idb);
	if (o == 19) {
		get_str(in, name, sizeof(name));
		nvlist_add_string(nvl, "op", name);
	} else {
		nvlist_add_string(nvl, "op", OPS[o].name);
		for (i = 0; i < 5 && OPS[o].keys[i].key != NULL; i++)
			if ((km & (1 << i)) != 0)
				add_value(in, nvl, OPS[o].keys[i].key,
				    (tm & (1 << i)) != 0 ?
				    (enum type)((OPS[o].keys[i].type + 1) % 4) :
				    OPS[o].keys[i].type);
	}
	(void)fa_get(in, &fl);
	if ((fl & 1) != 0)
		nvlist_add_bool(nvl, "x", true);
	buf = nvlist_pack(nvl, &len);
	nvlist_destroy(nvl);
	if (buf == NULL)
		abort();
	if (c->fd >= 0)
		from_client(c, buf, len, fl);
	free(buf);
}

static void
raw(struct fa_in *in)
{
	static uint8_t buf[RAW_MAX];
	uint8_t ci = 0, hi = 0, lo = 0;
	struct cl *c;
	size_t len;

	(void)fa_get(in, &ci);
	(void)fa_get(in, &hi);
	(void)fa_get(in, &lo);
	c = &cls[ci % NCL];
	len = fa_take(in, buf, ((size_t)hi << 8 | lo) % RAW_MAX);
	if (c->fd >= 0 && len > 0)
		from_client(c, buf, len, 0);
}

/* --- Engine events --- */

/* The fake engine's requests, the last of each kind. */
static uint32_t
some_req(uint8_t sel)
{
	const uint32_t r[] = { fake.scan_req, fake.pair_req, fake.connect_req,
	    fake.answer_req, fake.cancel_req, fake.reconnect_req,
	    fake.disconnect_req, fake.classic_scan_req, fake.classic_pair_req,
	    fake.classic_connect_req, fake.classic_disconnect_req,
	    fake.classic_unplug_req, fake.gatt_list_req, fake.gatt_read_req,
	    fake.gatt_write_req, fake.gatt_watch_req };

	return (r[sel % nitems(r)]);
}

static uint32_t
some_dev(uint8_t sel)
{
	const uint32_t d[] = { fake.pair_dev.dev, fake.connect_dev.dev,
	    fake.classic_pair_dev, fake.classic_connect_dev,
	    fake.list[0].dev };

	return (d[sel % nitems(d)]);
}

static uint32_t
max_req(void)
{
	uint32_t m = fake.start_req;
	uint8_t i;

	for (i = 0; i < 16; i++)
		m = MAX(m, some_req(i));
	return (MAX(m, fake.classic_start_req));
}

static void
engine_event(struct fa_in *in)
{
	static const int errors[] = { 0, EIO, ETIMEDOUT, ECANCELED, EACCES,
	    EBUSY, ENOENT, ENOTCONN };
	struct engine_event e;
	uint8_t k = 0, a = 0, b = 0, x[3] = { 0 };

	(void)fa_get(in, &k);
	(void)fa_get(in, &a);
	(void)fa_get(in, &b);
	memset(&e, 0, sizeof(e));
	switch (k % 8) {
	case 0:
		e.kind = ENGINE_FOUND;
		e.found.classic = (a & 0x80) != 0;
		e.found.addr_type = e.found.classic ? 0 : ENGINE_ADDR_RANDOM;
		e.found.addr[0] = (uint8_t)(0x60 + a % 4);
		e.found.addr[5] = 0xc0;
		e.found.rssi = -50;
		e.found.connectable = true;
		if ((a & 0x40) != 0) {
			e.found.has_appearance = true;
			e.found.appearance = (uint16_t)(0x03c0 + b % 4);
		}
		e.found.name_len = (uint8_t)fa_take(in,
		    (uint8_t *)e.found.name, MIN((size_t)b, ENGINE_NAME_MAX));
		break;
	case 1:
		e.kind = ENGINE_DONE;
		e.req = some_req(a);
		e.error = errors[b % nitems(errors)];
		break;
	case 2:
		e.kind = ENGINE_QUESTION;
		e.req = (a & 1) ? fake.classic_pair_req : fake.pair_req;
		e.dev = (a & 1) ? fake.classic_pair_dev : fake.pair_dev.dev;
		e.question = (enum engine_question)(b % 3);
		(void)fa_take(in, x, 3);
		e.code = ((uint32_t)x[0] << 16 | (uint32_t)x[1] << 8 | x[2]) %
		    1000000;
		e.seconds = 30;
		break;
	case 3:
		e.kind = ENGINE_KEYS;
		e.req = (a & 1) ? fake.classic_pair_req : fake.pair_req;
		e.dev = (a & 1) ? fake.classic_pair_dev : fake.pair_dev.dev;
		e.keys.key.present = true;
		memset(e.keys.key.ltk, 0x77, ENGINE_KEY_SIZE);
		e.keys.key.size = 16;
		e.keys.key.sc = (b & 1) != 0;
		break;
	case 4:
		e.kind = ENGINE_NEEDS_AGREEMENT;
		e.req = fake.pair_req;
		e.dev = fake.pair_dev.dev;
		e.seconds = 30;
		break;
	case 5:
		e.kind = ENGINE_CONNECTED;
		e.dev = some_dev(a);
		break;
	case 6:
		e.kind = ENGINE_DISCONNECTED;
		e.dev = some_dev(a);
		e.reason = b;
		break;
	default:
		e.kind = ENGINE_SECURED;
		e.dev = some_dev(a);
		e.key_size = 16;
		e.sc = (b & 1) != 0;
		break;
	}
	event(&e);
}

/* --- Each input --- */

static void
preload(void)
{
	struct device_store_device r;
	int fd;

	memset(&r, 0, sizeof(r));
	memset(r.id, 0xa1, sizeof(r.id));
	r.addr[0] = 0xa1;
	r.addr[5] = 0xc0;
	r.addr_type = DEVICE_STORE_ADDR_RANDOM_STATIC;
	r.transport = DEVICE_STORE_LE;
	r.reconnect = 1;
	r.name_len = 5;
	memcpy(r.name, "Mouse", 5);
	r.ltk.have = 1;
	memset(r.ltk.key, 0xa1, sizeof(r.ltk.key));
	r.ltk.size = 16;
	r.ltk.sc = 1;
	if (mkdir(dir_path, 0700) != 0 && errno != EEXIST)
		abort();
	if ((fd = open(dir_path, O_RDONLY | O_DIRECTORY)) < 0)
		abort();
	if (device_store_save(fd, &r) != 0)
		abort();
	close(fd);
}

static void
wipe(void)
{
	struct dirent *de;
	DIR *dir;

	if ((dir = opendir(dir_path)) != NULL) {
		while ((de = readdir(dir)) != NULL)
			if (strcmp(de->d_name, ".") != 0 &&
			    strcmp(de->d_name, "..") != 0)
				(void)unlinkat(dirfd(dir), de->d_name, 0);
		closedir(dir);
	}
	(void)rmdir(dir_path);
	(void)unlink(sock_path);
}

static void
setup(void)
{
	struct sockaddr_un sun;
	struct engine_event e;

	fake_reset();
	now_s = 100;
	clock_s_fn = fclock_s;
	clock_ms_fn = fclock_ms;
	client_peer_cred = fake_cred;
	daemon_hcsecd_read_fn = no_hcsecd;	/* G12 */
	hid_open = no_hid;
	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_UNIX;
	strlcpy(sun.sun_path, sock_path, sizeof(sun.sun_path));
	if ((lfd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0)) < 0 ||
	    bind(lfd, (struct sockaddr *)&sun, sizeof(sun)) != 0 ||
	    listen(lfd, 16) != 0)
		abort();
	if ((C = clients_new(lfd, GROUP)) == NULL)
		abort();
	if ((storefd = open(work, O_RDONLY | O_DIRECTORY)) < 0)
		abort();
	if ((D = daemon_new("ubt0", storefd, NULL, clients_event, C)) == NULL)
		abort();
	clients_attach(C, D);
	memset(&e, 0, sizeof(e));
	e.kind = ENGINE_DONE;
	e.req = fake.start_req;
	event(&e);
	turn();
}

/* Each request c has open cancelled, as a client would. */
static void
cancel_all(struct cl *c)
{
	uint64_t open[NIDS], id = 100000;
	nvlist_t *nvl;
	size_t len;
	void *buf;
	int i, n;

	drain(c);
	if (c->fd < 0 || !c->tracked)
		return;
	n = c->nids;
	memcpy(open, c->ids, sizeof(open));
	for (i = 0; i < n; i++) {
		if (open[i] == 0)
			continue;
		nvl = nvlist_create(0);
		nvlist_add_number(nvl, "id", id + (uint64_t)i);
		nvlist_add_string(nvl, "op", "cancel");
		nvlist_add_number(nvl, "request", open[i]);
		if ((buf = nvlist_pack(nvl, &len)) == NULL)
			abort();
		nvlist_destroy(nvl);
		if (send(c->fd, buf, len, MSG_EOR | MSG_DONTWAIT) ==
		    (ssize_t)len)
			id_add(c, id + (uint64_t)i);
		free(buf);
		turn();
		drain(c);
	}
}

/*
 * Each client's open requests cancelled, every engine request ended, the
 * clock on an hour each round, then each client checked.
 */
static void
finish(void)
{
	struct engine_event e;
	uint32_t r, done = 0, m;
	int round, i;

	for (i = 0; i < NCL; i++)
		if (cls[i].fd >= 0)
			cancel_all(&cls[i]);
	for (round = 0; round < 3; round++) {
		now_s += 3600;
		daemon_check(D);
		turn();
		m = max_req();
		for (r = done + 1; r <= m; r++) {
			memset(&e, 0, sizeof(e));
			e.kind = ENGINE_DONE;
			e.req = r;
			e.error = ECANCELED;
			event(&e);
		}
		done = MAX(done, m);
		turn();
	}
	for (i = 0; i < NCL; i++) {
		if (cls[i].fd < 0)
			continue;
		drain(&cls[i]);
		if (cls[i].fd >= 0 && cls[i].tracked && cls[i].nids != 0)
			abort();	/* a request never answered */
	}
}

static void
one(const uint8_t *data, size_t size)
{
	struct fa_in in = { data, size };
	uint8_t f = 0, s, v = 0;
	struct cl *c;
	int fds, i;

	fds = fa_fds();
	fa_count_start();
	memset(cls, 0, sizeof(cls));
	for (i = 0; i < NCL; i++)
		cls[i].fd = -1;
	nnum = ndev = queued = 0;
	(void)fa_get(&in, &f);
	if ((f & 1) != 0)
		preload();
	setup();
	while (fa_get(&in, &s)) {
		switch (s % 8) {
		case 0:
			(void)fa_get(&in, &v);
			connect_client(v);
			break;
		case 2:
			raw(&in);
			break;
		case 3:
			engine_event(&in);
			turn();
			break;
		case 4:
			(void)fa_get(&in, &v);
			c = &cls[v % NCL];
			(void)fa_get(&in, &v);
			switch (v % 4) {
			case 0:
				drain(c);
				break;
			case 1:
				c->reading = false;
				break;
			case 2:
				c->reading = true;
				break;
			default:
				cl_close(c);
				turn();
				break;
			}
			break;
		case 5:
			(void)fa_get(&in, &v);
			now_s += v;
			daemon_check(D);
			turn();
			break;
		default:
			built(&in);
			break;
		}
		drain_all();
	}
	finish();
	clients_free(C);
	daemon_free(D);
	close(lfd);
	close(storefd);
	for (i = 0; i < NCL; i++)
		cl_close(&cls[i]);
	wipe();
	fa_count_end();
	if (fa_fds() != fds)
		abort();
}

int
LLVMFuzzerInitialize(int *argc __unused, char ***argv __unused)
{
	const char *w = getenv("FUZZ_WORK");

	if (w == NULL || *w == '\0') {
		fprintf(stderr, "fuzz_client: FUZZ_WORK must name a folder\n");
		exit(2);
	}
	if ((mkdir(w, 0700) != 0 && errno != EEXIST) ||
	    realpath(w, work) == NULL) {
		fprintf(stderr, "fuzz_client: %s: %s\n", w, strerror(errno));
		exit(2);
	}
	snprintf(sock_path, sizeof(sock_path), "%s/s.sock", work);
	snprintf(dir_path, sizeof(dir_path), "%s/%s", work, DIR_NAME);
	if (strlen(sock_path) >= sizeof(((struct sockaddr_un *)0)->sun_path))
		abort();
	if ((utf8 = newlocale(LC_CTYPE_MASK, "C.UTF-8", NULL)) == NULL)
		abort();
	wipe();
	return (0);
}

int
LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static _Thread_local bool warmed;
	static const uint8_t warm[] = { 0x01, 0x00, 0x00, 0x01, 0x00,
	    0x00, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };

	if (!warmed) {
		warmed = true;
		fa_counting = false;
		(void)strerror(EIO);
		one(warm, sizeof(warm));
		fa_counting = true;
	}
	one(data, size);
	return (0);
}
