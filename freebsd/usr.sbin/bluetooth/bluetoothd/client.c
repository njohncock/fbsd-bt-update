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
 * The client socket, as client.h describes.  Section numbers are those
 * of docs/client.md.
 */

#include <sys/param.h>
#include <sys/event.h>
#include <sys/nv.h>
#include <sys/queue.h>
#include <sys/socket.h>
#include <sys/ucred.h>
#include <sys/un.h>

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <syslog.h>
#include <unistd.h>

#include "client.h"
#include "log.h"

#define	READS_MAX	64	/* messages from one client in one turn */
#define	VALUE_MAX	512	/* an ATT value (K48) */

enum level { VIEW, CONTROL };
enum rkind { R_SCAN, R_PAIR, R_FORGET, R_CONNECT, R_DISCONNECT, R_SET,
    R_ADAPTER, R_GATT_LIST, R_GATT_READ, R_GATT_WRITE, R_GATT_WATCH };

struct msg {
	STAILQ_ENTRY(msg)	next;
	size_t			len, off;
	bool			counted;	/* an event that may be lost */
	uint8_t			data[];
};
STAILQ_HEAD(msgq, msg);

struct req {
	bool		used;
	uint64_t	id;		/* the client's */
	uint32_t	num;		/* the daemon's */
	enum rkind	kind;
	bool		active;		/* scan: the adapter scans for it */
	int		transport;	/* scan: DAEMON_T_*, the devices sent */
	uint8_t		dev[DAEMON_ID_SIZE];	/* gatt-list: its page */
	size_t		from;
	uint16_t	handle;		/* gatt-watch */
	bool		on;
};

struct client {
	bool		used;
	bool		dead;		/* closed at the end of the turn */
	int		fd;
	enum level	level;
	bool		hello;
	bool		watch;
	int		nevents;	/* counted events waiting */
	size_t		reply_bytes;	/* replies waiting, in bytes */
	uint64_t	lost;		/* events dropped since the last told */
	size_t		inlen;
	uint8_t		in[CLIENT_IN_MAX];
	struct msgq	out;
	struct req	reqs[CLIENT_REQUESTS_MAX];
	struct cwatch {			/* answered gatt-watch ons (F6b2b) */
		bool		used;
		uint8_t		dev[DAEMON_ID_SIZE];
		uint16_t	handle;
	}		watches[CLIENT_WATCHES_MAX];
};

struct clients {
	int		 lfd, kq;
	gid_t		 control_gid;	/* the group bluetooth, or none */
	struct daemon	*d;
	uint32_t	 next_num;
	bool		 scanning;	/* the adapter scans */
	uint32_t	 scan_op;	/* a daemon_scan() not yet ended */
	bool		 scan_op_on;
	struct client	 cl[CLIENTS_MAX];
};

static int
real_peer_cred(int fd, struct xucred *xu)
{
	socklen_t len = sizeof(*xu);

	if (getsockopt(fd, SOL_LOCAL, LOCAL_PEERCRED, xu, &len) != 0)
		return (-1);
	if (xu->cr_version != XUCRED_VERSION) {
		errno = EINVAL;
		return (-1);
	}
	return (0);
}

#ifdef CLIENT_TESTING
int	(*client_peer_cred)(int fd, struct xucred *xu) = real_peer_cred;
#define	PEER_CRED(fd, x)	client_peer_cred(fd, x)
#else
#define	PEER_CRED(fd, x)	real_peer_cred(fd, x)
#endif

/*
 * Section 3: root, or a member of the group control_gid, has Control.
 * The kernel passes on at most XU_NGROUPS groups, the effective one
 * first (K12, K47); a full list without it may have cut it off, which
 * *cut says, so that the log can say why the client has View.
 */
static enum level
level_of(const struct xucred *xu, gid_t control_gid, bool *cut)
{
	int i, n;

	*cut = false;
	if (xu->cr_uid == 0)
		return (CONTROL);
	if (control_gid == CLIENT_NO_GROUP)
		return (VIEW);
	n = xu->cr_ngroups;
	if (n < 0 || n > XU_NGROUPS)
		n = 0;
	for (i = 0; i < n; i++)
		if (xu->cr_groups[i] == control_gid)
			return (CONTROL);
	*cut = n == XU_NGROUPS;
	return (VIEW);
}

/* Names. */

/* The length of one valid UTF-8 character at s, and its value; 0 if not. */
static size_t
utf8_char(const uint8_t *s, size_t len, uint32_t *cp)
{
	uint8_t lo, hi;
	size_t n, i;

	if (s[0] < 0x80) {
		*cp = s[0];
		return (1);
	}
	lo = 0x80;
	hi = 0xbf;
	if (s[0] >= 0xc2 && s[0] <= 0xdf)
		n = 2;
	else if (s[0] >= 0xe0 && s[0] <= 0xef) {
		n = 3;
		if (s[0] == 0xe0)
			lo = 0xa0;		/* not overlong */
		else if (s[0] == 0xed)
			hi = 0x9f;		/* not a surrogate */
	} else if (s[0] >= 0xf0 && s[0] <= 0xf4) {
		n = 4;
		if (s[0] == 0xf0)
			lo = 0x90;
		else if (s[0] == 0xf4)
			hi = 0x8f;		/* not above U+10FFFF */
	} else
		return (0);
	if (len < n || s[1] < lo || s[1] > hi)
		return (0);
	*cp = s[0] & (0xff >> (n + 1));
	for (i = 1; i < n; i++) {
		if ((s[i] & 0xc0) != 0x80)
			return (0);
		*cp = (*cp << 6) | (s[i] & 0x3f);
	}
	return (n);
}

void
client_clean_name(const uint8_t *name, size_t len,
    char out[CLIENT_NAME_MAX + 1])
{
	static const uint8_t bad[3] = { 0xef, 0xbf, 0xbd };	/* U+FFFD */
	const uint8_t *piece;
	size_t i, n, o, plen;
	uint32_t cp;

	for (i = o = 0; i < len; i += n) {
		if ((n = utf8_char(name + i, len - i, &cp)) == 0 ||
		    cp < 0x20 || cp == 0x7f || (cp >= 0x80 && cp <= 0x9f)) {
			piece = bad;
			plen = sizeof(bad);
			if (n == 0)
				n = 1;
		} else {
			piece = name + i;
			plen = n;
		}
		if (o + plen > CLIENT_NAME_MAX)
			break;
		memcpy(out + o, piece, plen);
		o += plen;
	}
	out[o] = '\0';
}

/* Sending. */

static void
watch_write(struct clients *c, struct client *cl)
{
	struct kevent k;

	EV_SET(&k, cl->fd, EVFILT_WRITE, EV_ADD | EV_ONESHOT, 0, 0, NULL);
	if (kevent(c->kq, &k, 1, NULL, 0, NULL) != 0)
		cl->dead = true;
}

static void
append(struct client *cl, nvlist_t *nvl, bool counted)
{
	struct msg *m;
	void *data;
	size_t len;

	data = nvlist_pack(nvl, &len);
	nvlist_destroy(nvl);
	if (data == NULL || len > CLIENT_OUT_MAX) {
		log_msg(LOG_ERR, "client: a message could not be sent");
		free(data);
		return;
	}
	/* Section 9: a client that does not read its replies is closed. */
	if (!counted && cl->reply_bytes + len > CLIENT_REPLIES_BYTES_MAX) {
		log_msg(LOG_WARNING, "client: replies not read; closed");
		free(data);
		cl->dead = true;
		return;
	}
	if ((m = malloc(sizeof(*m) + len)) == NULL) {
		free(data);
		cl->dead = true;
		return;
	}
	m->len = len;
	m->off = 0;
	m->counted = counted;
	memcpy(m->data, data, len);
	free(data);
	STAILQ_INSERT_TAIL(&cl->out, m, next);
	if (counted)
		cl->nevents++;
	else
		cl->reply_bytes += len;
}

/*
 * Sends what waits.  A send cut short is carried on with the rest, each
 * piece with MSG_EOR: the kernel marks only the piece that ends the
 * message (K46; mc_uiotomc() in sys/kern/uipc_mbuf.c).
 */
static void
flush(struct clients *c, struct client *cl)
{
	struct msg *m;
	nvlist_t *nvl;
	ssize_t n;

	while (!cl->dead && (m = STAILQ_FIRST(&cl->out)) != NULL) {
		n = send(cl->fd, m->data + m->off, m->len - m->off,
		    MSG_EOR | MSG_DONTWAIT | MSG_NOSIGNAL);
		if (n < 0) {
			if (errno == EAGAIN || errno == ENOBUFS)
				watch_write(c, cl);
			else
				cl->dead = true;
			return;
		}
		m->off += (size_t)n;
		if (m->off < m->len)
			continue;
		STAILQ_REMOVE_HEAD(&cl->out, next);
		if (m->counted)
			cl->nevents--;
		else
			cl->reply_bytes -= m->len;
		free(m);
		/* Room again: one lost event says how many (section 7). */
		if (cl->lost > 0 && cl->nevents < CLIENT_EVENTS_MAX) {
			nvl = nvlist_create(0);
			nvlist_add_string(nvl, "event", CLIENT_EV_LOST);
			nvlist_add_number(nvl, "count", cl->lost);
			cl->lost = 0;
			append(cl, nvl, true);
		}
	}
}

/* Queues a message; an event that may be lost is dropped when full. */
static void
queue(struct clients *c, struct client *cl, nvlist_t *nvl, bool counted)
{
	if (cl->dead) {
		nvlist_destroy(nvl);
		return;
	}
	if (counted && (cl->nevents >= CLIENT_EVENTS_MAX || cl->lost > 0)) {
		cl->lost++;
		nvlist_destroy(nvl);
		return;
	}
	append(cl, nvl, counted);
	flush(c, cl);
}

static const char *
error_word(int error)
{
	switch (error) {
	case 0:
		return (CLIENT_W_OK);
	case ENEEDAUTH:
		return (CLIENT_W_NEEDS_CONFIRMATION);
	case EBUSY:
		return ("busy");
	case ETIMEDOUT:
		return ("timed-out");
	case ECANCELED:
		return ("cancelled");
	case ENOENT:
		return (CLIENT_W_NO_DEVICE);
	case EPROTOTYPE:
		return (CLIENT_W_WRONG_TRANSPORT);
	case EAUTH:
	case EPERM:
		return ("rejected");
	case ENOTCONN:
		return ("unreachable");
	case ENXIO:
		return ("no-adapter");
	case ENETDOWN:
		return ("adapter-off");
	default:
		return ("failed");
	}
}

static nvlist_t *
reply_new(uint64_t id, const char *word)
{
	nvlist_t *nvl;

	nvl = nvlist_create(0);
	nvlist_add_number(nvl, "id", id);
	nvlist_add_string(nvl, "error", word);
	return (nvl);
}

static void
reply(struct clients *c, struct client *cl, uint64_t id, const char *word)
{
	queue(c, cl, reply_new(id, word), false);
}

/* Devices as clients see them (section 7). */

static void
id_text(const uint8_t id[DAEMON_ID_SIZE], char out[2 * DAEMON_ID_SIZE + 1])
{
	int i;

	for (i = 0; i < DAEMON_ID_SIZE; i++)
		(void)snprintf(out + 2 * i, 3, "%02x", id[i]);
}

static int
hex(char ch)
{
	if (ch >= '0' && ch <= '9')
		return (ch - '0');
	if (ch >= 'a' && ch <= 'f')
		return (ch - 'a' + 10);
	if (ch >= 'A' && ch <= 'F')
		return (ch - 'A' + 10);
	return (-1);
}

static int
id_parse(const char *s, uint8_t id[DAEMON_ID_SIZE])
{
	int i, hi, lo;

	if (strlen(s) != 2 * DAEMON_ID_SIZE)
		return (-1);
	for (i = 0; i < DAEMON_ID_SIZE; i++) {
		if ((hi = hex(s[2 * i])) < 0 || (lo = hex(s[2 * i + 1])) < 0)
			return (-1);
		id[i] = (uint8_t)(hi << 4 | lo);
	}
	return (0);
}

static void
addr_text(const uint8_t a[ENGINE_ADDR_SIZE], char out[18])
{
	(void)snprintf(out, 18, "%02x:%02x:%02x:%02x:%02x:%02x",
	    a[5], a[4], a[3], a[2], a[1], a[0]);
}

/* The saved kind, or the one advertised now. */
static const char *
kind_word(const struct daemon_device *v)
{
	if (v->kind[0] != '\0')
		return (v->kind);
	if (!v->has_appearance && v->has_class)
		return (daemon_class_word(v->class_of_device));
	return (daemon_kind_word(v->has_appearance, v->appearance));
}

/*
 * abilities as a list of strings (section 7), left out when there are
 * none, since libnv has no empty list (nvpair_create_string_array()).
 */
static void
add_abilities(nvlist_t *nvl, const char *text)
{
	char buf[DEVICE_STORE_ABILITIES_MAX + 1], *w[16], *p, *q;
	size_t n;

	(void)strlcpy(buf, text, sizeof(buf));
	n = 0;
	for (p = buf; n < nitems(w) && (q = strsep(&p, ",")) != NULL; )
		if (*q != '\0')
			w[n++] = q;
	if (n > 0)
		nvlist_add_string_array(nvl, "abilities",
		    (const char * const *)w, n);
}

static nvlist_t *
device_nvl(struct clients *c, const struct daemon_device *v, bool found)
{
	char text[CLIENT_NAME_MAX + 1], addr[18];
	uint8_t a[ENGINE_ADDR_SIZE];
	nvlist_t *nvl;

	nvl = nvlist_create(0);
	id_text(v->id, text);
	nvlist_add_string(nvl, "device", text);
	daemon_addr(c->d, a);
	addr_text(a, addr);
	nvlist_add_string(nvl, "adapter", addr);
	client_clean_name(v->name, v->name_len, text);
	nvlist_add_string(nvl, "name", text);
	if (v->alias_len > 0) {
		client_clean_name(v->alias, v->alias_len, text);
		nvlist_add_string(nvl, "alias", text);
	}
	addr_text(v->addr, addr);
	nvlist_add_string(nvl, "address", addr);
	nvlist_add_string(nvl, "kind", kind_word(v));
	nvlist_add_string(nvl, "transport",
	    v->classic ? CLIENT_TRANSPORT_CLASSIC : "le");
	if (v->has_class)
		nvlist_add_number(nvl, "class", v->class_of_device);
	nvlist_add_bool(nvl, "paired", v->paired);
	if (!found)
		add_abilities(nvl, v->abilities);
	if (found) {
		/* dBm, signed, in two's complement; left out if unknown. */
		if (v->rssi != 127)
			nvlist_add_number(nvl, "signal",
			    (uint64_t)(int64_t)v->rssi);
	} else {
		nvlist_add_bool(nvl, "connected", v->connected);
		nvlist_add_bool(nvl, "reconnect", v->reconnect);
		/* Only while its saved key is refused (task G9b) */
		if (v->key_refused)
			nvlist_add_bool(nvl, "key-refused", true);
		/* Percent, while connected (task F6a, D167) */
		if (v->battery >= 0 && v->battery <= 100)
			nvlist_add_number(nvl, "battery",
			    (uint64_t)v->battery);
	}
	return (nvl);
}

/* Requests. */

static nvlist_t *
adapter_nvl(const struct daemon_adapter *a)
{
	char addr[18], name[CLIENT_NAME_MAX + 1];
	nvlist_t *nvl;

	nvl = nvlist_create(0);
	addr_text(a->addr, addr);
	nvlist_add_string(nvl, "address", addr);
	nvlist_add_string(nvl, "unit", a->unit);
	client_clean_name((const uint8_t *)a->name, strlen(a->name), name);
	nvlist_add_string(nvl, "name", name);
	nvlist_add_bool(nvl, "on", a->on);
	nvlist_add_bool(nvl, "ssp", !a->ssp_off);	/* G2b2b, D165 */
	nvlist_add_bool(nvl, "default", true);	/* the only one (D123) */
	return (nvl);
}

struct key {
	const char	*name;
	int		 type;
	bool		 required;
};

typedef void	op_cb(struct clients *, struct client *, uint64_t,
		    const nvlist_t *, enum rkind);

static op_cb	op_hello, op_devices, op_watch, op_scan, op_pair,
		op_pair_incoming, op_answer,
		op_device, op_cancel, op_adapters, op_adapter_set, op_refresh,
		op_gatt, op_gatt_watch;

struct op {
	const char	*name;
	enum level	 level;		/* section 3: checked in one place */
	struct key	 keys[5];
	op_cb		*run;
	enum rkind	 kind;		/* for op_device() and op_gatt() */
};

static const struct op ops[] = {
	{ CLIENT_OP_HELLO, VIEW, { { "version", NV_TYPE_NUMBER, true } },
	    .run = op_hello },
	{ CLIENT_OP_DEVICES, VIEW, { { "adapter", NV_TYPE_STRING, false },
	    { "from", NV_TYPE_NUMBER, false } },
	    .run = op_devices },
	{ CLIENT_OP_WATCH, VIEW, { { "on", NV_TYPE_BOOL, true } },
	    .run = op_watch },
	{ CLIENT_OP_SCAN, CONTROL, { { "adapter", NV_TYPE_STRING, false },
	    { "transport", NV_TYPE_STRING, false } },
	    .run = op_scan },
	{ CLIENT_OP_PAIR, CONTROL, { { "device", NV_TYPE_STRING, true },
	    { "can-show", NV_TYPE_BOOL, true },
	    { "can-enter", NV_TYPE_BOOL, true },
	    { "agreed", NV_TYPE_BOOL, false },
	    { "transport", NV_TYPE_STRING, false } },
	    .run = op_pair },
	/* G14, D625: one adapter, so adapter is not looked at. */
	{ CLIENT_OP_PAIR_INCOMING, CONTROL, {
	    { "adapter", NV_TYPE_STRING, false },
	    { "seconds", NV_TYPE_NUMBER, true },
	    { "can-show", NV_TYPE_BOOL, true },
	    { "can-enter", NV_TYPE_BOOL, true } },
	    .run = op_pair_incoming },
	{ CLIENT_OP_ANSWER, CONTROL, { { "request", NV_TYPE_NUMBER, true },
	    { "accept", NV_TYPE_BOOL, false },
	    { "code", NV_TYPE_STRING, false } },
	    .run = op_answer },
	{ CLIENT_OP_FORGET, CONTROL, { { "device", NV_TYPE_STRING, true } },
	    .run = op_device, .kind = R_FORGET },
	{ CLIENT_OP_CANCEL, CONTROL, { { "request", NV_TYPE_NUMBER, true } },
	    .run = op_cancel },
	{ CLIENT_OP_CONNECT, CONTROL, { { "device", NV_TYPE_STRING, true } },
	    .run = op_device, .kind = R_CONNECT },
	{ CLIENT_OP_DISCONNECT, CONTROL, { { "device", NV_TYPE_STRING, true } },
	    .run = op_device, .kind = R_DISCONNECT },
	{ CLIENT_OP_DEVICE_SET, CONTROL, { { "device", NV_TYPE_STRING, true },
	    { "alias", NV_TYPE_STRING, false },
	    { "reconnect", NV_TYPE_BOOL, false } },
	    .run = op_device, .kind = R_SET },
	{ CLIENT_OP_ADAPTERS, VIEW, { { "from", NV_TYPE_NUMBER, false } },
	    .run = op_adapters },
	/* No default until Phase 3 (D123). */
	{ CLIENT_OP_ADAPTER_SET, CONTROL, { { "adapter", NV_TYPE_STRING, false },
	    { "on", NV_TYPE_BOOL, false },
	    { "name", NV_TYPE_STRING, false },
	    { "ssp", NV_TYPE_BOOL, false } },
	    .run = op_adapter_set },
	{ CLIENT_OP_REFRESH, CONTROL, { { "reason", NV_TYPE_STRING, true } },
	    .run = op_refresh },
	/* Task F6b1, D169 */
	{ CLIENT_OP_GATT_LIST, CONTROL, { { "device", NV_TYPE_STRING, true },
	    { "from", NV_TYPE_NUMBER, false } },
	    .run = op_gatt, .kind = R_GATT_LIST },
	{ CLIENT_OP_GATT_READ, CONTROL, { { "device", NV_TYPE_STRING, true },
	    { "generation", NV_TYPE_NUMBER, true },
	    { "handle", NV_TYPE_NUMBER, true } },
	    .run = op_gatt, .kind = R_GATT_READ },
	/* Task F6b2a, D177 */
	{ CLIENT_OP_GATT_WRITE, CONTROL, { { "device", NV_TYPE_STRING, true },
	    { "generation", NV_TYPE_NUMBER, true },
	    { "handle", NV_TYPE_NUMBER, true },
	    { "value", NV_TYPE_BINARY, false },	/* none: empty */
	    { "response", NV_TYPE_BOOL, true } },
	    .run = op_gatt, .kind = R_GATT_WRITE },
	/* Task F6b2b, D201 */
	{ CLIENT_OP_GATT_WATCH, CONTROL, { { "device", NV_TYPE_STRING, true },
	    { "generation", NV_TYPE_NUMBER, true },
	    { "handle", NV_TYPE_NUMBER, true },
	    { "on", NV_TYPE_BOOL, true } },
	    .run = op_gatt_watch, .kind = R_GATT_WATCH },
};

/* Every key known and of its type, every required one there. */
static bool
keys_ok(const nvlist_t *nvl, const struct op *op)
{
	const char *name;
	void *cookie;
	size_t i;
	int type;

	cookie = NULL;
	while ((name = nvlist_next(nvl, &type, &cookie)) != NULL) {
		if (strcmp(name, "id") == 0 || strcmp(name, "op") == 0)
			continue;
		for (i = 0; i < nitems(op->keys) && op->keys[i].name != NULL;
		    i++)
			if (strcmp(name, op->keys[i].name) == 0)
				break;
		if (i == nitems(op->keys) || op->keys[i].name == NULL ||
		    op->keys[i].type != type)
			return (false);
	}
	for (i = 0; i < nitems(op->keys) && op->keys[i].name != NULL; i++)
		if (op->keys[i].required &&
		    !nvlist_exists_type(nvl, op->keys[i].name,
		    op->keys[i].type))
			return (false);
	return (true);
}

static struct req *
req_new(struct clients *c, struct client *cl, uint64_t id, enum rkind kind)
{
	int i;

	for (i = 0; i < CLIENT_REQUESTS_MAX; i++)
		if (!cl->reqs[i].used) {
			memset(&cl->reqs[i], 0, sizeof(cl->reqs[i]));
			cl->reqs[i].used = true;
			cl->reqs[i].id = id;
			cl->reqs[i].kind = kind;
			cl->reqs[i].num = c->next_num++;
			if (c->next_num == 0)
				c->next_num = 1;
			return (&cl->reqs[i]);
		}
	return (NULL);
}

static struct req *
req_by_id(struct client *cl, uint64_t id)
{
	int i;

	for (i = 0; i < CLIENT_REQUESTS_MAX; i++)
		if (cl->reqs[i].used && cl->reqs[i].id == id)
			return (&cl->reqs[i]);
	return (NULL);
}

static struct req *
req_by_num(struct clients *c, uint32_t num, struct client **clp)
{
	int i, j;

	for (i = 0; i < CLIENTS_MAX; i++) {
		if (!c->cl[i].used)
			continue;
		for (j = 0; j < CLIENT_REQUESTS_MAX; j++)
			if (c->cl[i].reqs[j].used &&
			    c->cl[i].reqs[j].num == num) {
				*clp = &c->cl[i];
				return (&c->cl[i].reqs[j]);
			}
	}
	return (NULL);
}

static void	scans_end(struct clients *, const char *);

/*
 * The adapter scans while at least one client wants it (section 5): one
 * daemon_scan() at a time, and again after it if wishes changed.
 */
static void
scan_sync(struct clients *c)
{
	bool want;
	int i, j, error;
	uint32_t num;

	if (c->scan_op != 0 || c->d == NULL)
		return;
	want = false;
	for (i = 0; i < CLIENTS_MAX; i++)
		for (j = 0; j < CLIENT_REQUESTS_MAX; j++)
			if (c->cl[i].used && c->cl[i].reqs[j].used &&
			    c->cl[i].reqs[j].kind == R_SCAN)
				want = true;
	if (want == c->scanning)
		return;
	num = c->next_num++;
	if (c->next_num == 0)
		c->next_num = 1;
	if ((error = daemon_scan(c->d, num, want)) != 0) {
		/* No adapter, or it is off: those waiting are told. */
		if (want && (error == ENXIO || error == ENETDOWN))
			scans_end(c, error_word(error));
		else
			log_msg(LOG_WARNING, "client: scan %s: %s",
			    want ? "on" : "off", strerror(error));
		return;
	}
	c->scan_op = num;
	c->scan_op_on = want;
}

/* The scan ended for all who wanted it, with this word. */
static void
scans_end(struct clients *c, const char *word)
{
	int i, j;

	for (i = 0; i < CLIENTS_MAX; i++)
		for (j = 0; j < CLIENT_REQUESTS_MAX; j++) {
			struct req *r = &c->cl[i].reqs[j];

			if (!c->cl[i].used || !r->used || r->kind != R_SCAN)
				continue;
			reply(c, &c->cl[i], r->id, word);
			r->used = false;
		}
}

/* The adapter scans: every scan request now gets found devices. */
static void
scans_active(struct clients *c)
{
	int i, j;

	for (i = 0; i < CLIENTS_MAX; i++)
		for (j = 0; j < CLIENT_REQUESTS_MAX; j++)
			if (c->cl[i].used && c->cl[i].reqs[j].used &&
			    c->cl[i].reqs[j].kind == R_SCAN)
				c->cl[i].reqs[j].active = true;
}

static void
op_hello(struct clients *c, struct client *cl, uint64_t id,
    const nvlist_t *nvl, enum rkind kind __unused)
{
	static const char *features[] = { "devices", "watch", "scan", "pair",
	    "forget", "connect", "disconnect", "device-set", "adapters",
	    "adapter-set", "refresh", "gatt-list", "gatt-read",
	    "gatt-write", "gatt-watch", "transport" };
	nvlist_t *r;

	if (nvlist_get_number(nvl, "version") != CLIENT_VERSION) {
		r = reply_new(id, "version");
		nvlist_add_number(r, "version", CLIENT_VERSION);
		queue(c, cl, r, false);
		return;
	}
	cl->hello = true;
	r = reply_new(id, CLIENT_W_OK);
	nvlist_add_number(r, "version", CLIENT_VERSION);
	nvlist_add_string(r, "level", cl->level == CONTROL ? "control" :
	    "view");
	nvlist_add_string_array(r, "features", features, nitems(features));
	queue(c, cl, r, false);
}

static void
op_devices(struct clients *c, struct client *cl, uint64_t id,
    const nvlist_t *nvl, enum rkind kind __unused)
{
	struct daemon_device *list;
	nvlist_t *items[CLIENT_ITEMS_MAX], *r;
	size_t i, n, from, k;

	from = nvlist_exists_number(nvl, "from") ?
	    (size_t)nvlist_get_number(nvl, "from") : 0;
	if ((list = calloc(DEVICE_STORE_DEVICES_MAX, sizeof(*list))) == NULL) {
		reply(c, cl, id, "failed");
		return;
	}
	n = daemon_devices(c->d, list, DEVICE_STORE_DEVICES_MAX);
	if (n > DEVICE_STORE_DEVICES_MAX)
		n = DEVICE_STORE_DEVICES_MAX;
	r = reply_new(id, CLIENT_W_OK);
	for (i = from, k = 0; i < n && k < CLIENT_ITEMS_MAX; i++, k++)
		items[k] = device_nvl(c, &list[i], false);
	if (k > 0)
		nvlist_add_nvlist_array(r, "items",
		    (const nvlist_t * const *)items, k);
	while (k > 0)
		nvlist_destroy(items[--k]);
	if (i < n)
		nvlist_add_number(r, "next", i);
	free(list);
	queue(c, cl, r, false);
}

/* A request's transport: DAEMON_T_*, or -1 if not a known word. */
static int
transport_of(const nvlist_t *nvl)
{
	const char *t;

	if (!nvlist_exists_string(nvl, "transport"))
		return (DAEMON_T_ANY);
	t = nvlist_get_string(nvl, "transport");
	if (strcmp(t, CLIENT_TRANSPORT_CLASSIC) == 0)
		return (DAEMON_T_CLASSIC);
	if (strcmp(t, CLIENT_TRANSPORT_LE) == 0)
		return (DAEMON_T_LE);
	return (-1);
}

static void
op_pair(struct clients *c, struct client *cl, uint64_t id,
    const nvlist_t *nvl, enum rkind kind __unused)
{
	uint8_t dev[DAEMON_ID_SIZE];
	struct req *r;
	int error, t;

	if (id_parse(nvlist_get_string(nvl, "device"), dev) != 0 ||
	    (t = transport_of(nvl)) < 0) {
		reply(c, cl, id, "bad-request");
		return;
	}
	if ((r = req_new(c, cl, id, R_PAIR)) == NULL) {
		reply(c, cl, id, "limit");
		return;
	}
	error = daemon_pair_entering(c->d, r->num, dev,
	    nvlist_get_bool(nvl, "can-show"),
	    nvlist_get_bool(nvl, "can-enter"),
	    nvlist_exists_bool(nvl, "agreed") &&
	    nvlist_get_bool(nvl, "agreed"), t);
	if (error != 0) {
		r->used = false;
		reply(c, cl, id, "failed");
	}
}

/*
 * pair-incoming (G14, D625): a window of seconds, 31 to 60, in which an
 * unknown Classic device may start pairing.  can-enter is taken and not
 * used: a PIN asked in it is declined.
 */
static void
op_pair_incoming(struct clients *c, struct client *cl, uint64_t id,
    const nvlist_t *nvl, enum rkind kind __unused)
{
	uint64_t seconds = nvlist_get_number(nvl, "seconds");
	struct req *r;

	if (seconds < DAEMON_INCOMING_MIN || seconds > DAEMON_INCOMING_MAX) {
		reply(c, cl, id, "bad-request");
		return;
	}
	if ((r = req_new(c, cl, id, R_PAIR)) == NULL) {
		reply(c, cl, id, "limit");
		return;
	}
	if (daemon_pair_incoming(c->d, r->num, (int)seconds,
	    nvlist_get_bool(nvl, "can-show")) != 0) {
		r->used = false;
		reply(c, cl, id, "failed");
	}
}

/* forget, connect, disconnect and device-set: one known device. */
static void
op_device(struct clients *c, struct client *cl, uint64_t id,
    const nvlist_t *nvl, enum rkind kind)
{
	char alias[CLIENT_NAME_MAX + 1];
	uint8_t dev[DAEMON_ID_SIZE];
	const char *a;
	struct req *r;
	int error, on;

	if (id_parse(nvlist_get_string(nvl, "device"), dev) != 0) {
		reply(c, cl, id, "bad-request");
		return;
	}
	a = nvlist_exists_string(nvl, "alias") ?
	    nvlist_get_string(nvl, "alias") : NULL;
	on = nvlist_exists_bool(nvl, "reconnect") ?
	    nvlist_get_bool(nvl, "reconnect") : -1;
	if (kind == R_SET && a == NULL && on == -1) {
		reply(c, cl, id, "bad-request");	/* nothing to set */
		return;
	}
	if ((r = req_new(c, cl, id, kind)) == NULL) {
		reply(c, cl, id, "limit");
		return;
	}
	switch (kind) {
	case R_CONNECT:
		error = daemon_connect(c->d, r->num, dev);
		break;
	case R_DISCONNECT:
		error = daemon_disconnect(c->d, r->num, dev);
		break;
	case R_SET:
		/* Cleaned as names are, before it is saved (D121). */
		if (a != NULL)
			client_clean_name((const uint8_t *)a, strlen(a),
			    alias);
		error = daemon_device_set(c->d, r->num, dev,
		    a != NULL ? (const uint8_t *)alias : NULL,
		    a != NULL ? strlen(alias) : 0, on);
		break;
	default:
		error = daemon_forget(c->d, r->num, dev);
		break;
	}
	if (error != 0) {
		r->used = false;
		reply(c, cl, id, "failed");
	}
}

static void
op_adapters(struct clients *c, struct client *cl, uint64_t id,
    const nvlist_t *nvl, enum rkind kind __unused)
{
	struct daemon_adapter a;
	nvlist_t *item, *r;

	r = reply_new(id, CLIENT_W_OK);
	if ((!nvlist_exists_number(nvl, "from") ||
	    nvlist_get_number(nvl, "from") == 0) && daemon_adapter(c->d, &a)) {
		item = adapter_nvl(&a);
		nvlist_add_nvlist_array(r, "items",
		    (const nvlist_t * const *)&item, 1);
		nvlist_destroy(item);
	}
	queue(c, cl, r, false);
}

static void
op_adapter_set(struct clients *c, struct client *cl, uint64_t id,
    const nvlist_t *nvl, enum rkind kind __unused)
{
	char name[CLIENT_NAME_MAX + 1];
	const char *n;
	struct req *r;
	int on;

	n = nvlist_exists_string(nvl, "name") ?
	    nvlist_get_string(nvl, "name") : NULL;
	on = nvlist_exists_bool(nvl, "on") ?
	    nvlist_get_bool(nvl, "on") : -1;
	/* `ssp` is set alone, saved (G2b2b, D165). */
	if (nvlist_exists_bool(nvl, "ssp")) {
		if (n != NULL || on != -1) {
			reply(c, cl, id, "bad-request");
			return;
		}
		if ((r = req_new(c, cl, id, R_ADAPTER)) == NULL) {
			reply(c, cl, id, "limit");
			return;
		}
		if (daemon_adapter_ssp(c->d, r->num,
		    nvlist_get_bool(nvl, "ssp")) != 0) {
			r->used = false;
			reply(c, cl, id, "failed");
		}
		return;
	}
	if (n == NULL && on == -1) {
		reply(c, cl, id, "bad-request");	/* nothing to set */
		return;
	}
	if ((r = req_new(c, cl, id, R_ADAPTER)) == NULL) {
		reply(c, cl, id, "limit");
		return;
	}
	/* Cleaned as names are, before it is saved (D123). */
	if (n != NULL)
		client_clean_name((const uint8_t *)n, strlen(n), name);
	if (daemon_adapter_set(c->d, r->num,
	    n != NULL ? (const uint8_t *)name : NULL,
	    n != NULL ? strlen(name) : 0, on) != 0) {
		r->used = false;
		reply(c, cl, id, "failed");
	}
}

/*
 * The answer to an enter-pin question (G2b2b, D165): `code`, 1 to 16
 * octets, or `accept` false to refuse.  Other questions wait for none.
 */
static void
op_answer(struct clients *c, struct client *cl, uint64_t id,
    const nvlist_t *nvl, enum rkind kind __unused)
{
	struct req *r;
	const char *pin;
	size_t len;
	int error;

	r = req_by_id(cl, nvlist_get_number(nvl, "request"));
	if (r == NULL || r->kind != R_PAIR ||
	    nvlist_exists_string(nvl, "code") ==
	    nvlist_exists_bool(nvl, "accept")) {
		reply(c, cl, id, "bad-request");
		return;
	}
	if (nvlist_exists_string(nvl, "code")) {
		/* enter-pin */
		pin = nvlist_get_string(nvl, "code");
		len = strlen(pin);
		error = len < 1 || len > 16 ? EINVAL :
		    daemon_pin(c->d, r->num, pin, len);
	} else if (nvlist_get_bool(nvl, "accept")) {
		/* compare: the same number (G2b2c); incoming: let in (G14) */
		error = daemon_compare(c->d, r->num, true);
	} else {
		/* compare: not the same; or enter-pin refused */
		if ((error = daemon_compare(c->d, r->num, false)) == ENOENT)
			error = daemon_pin(c->d, r->num, NULL, 0);
	}
	reply(c, cl, id, error == 0 ? CLIENT_W_OK : "bad-request");
}

static void
op_refresh(struct clients *c, struct client *cl, uint64_t id,
    const nvlist_t *nvl, enum rkind kind __unused)
{
	const char *why = nvlist_get_string(nvl, "reason");
	struct req *r;

	if (strcmp(why, "adapters") != 0 && strcmp(why, "resume") != 0) {
		reply(c, cl, id, "bad-request");
		return;
	}
	if ((r = req_new(c, cl, id, R_ADAPTER)) == NULL) {
		reply(c, cl, id, "limit");
		return;
	}
	if (daemon_refresh(c->d, r->num, why) != 0) {
		r->used = false;
		reply(c, cl, id, "failed");
	}
}

static void
op_cancel(struct clients *c, struct client *cl, uint64_t id,
    const nvlist_t *nvl, enum rkind kind __unused)
{
	struct req *r;

	/* One that has ended already is not an error: the two crossed. */
	if ((r = req_by_id(cl, nvlist_get_number(nvl, "request"))) != NULL) {
		switch (r->kind) {
		case R_SCAN:
			reply(c, cl, r->id, "cancelled");
			r->used = false;
			scan_sync(c);
			break;
		case R_PAIR:
		case R_CONNECT:
			(void)daemon_cancel(c->d, r->num);
			break;
		default:
			break;	/* replied to at once */
		}
	}
	reply(c, cl, id, CLIENT_W_OK);
}

/* --- GATT for clients (section 4, task F6b1, D169) --- */

/*
 * A GATT request's error.  The device's own ATT error is device-error,
 * with its code; those that ask for a stronger link are needs-pairing
 * (Vol 3 Part F, 3.4.1.1: Insufficient Authentication 0x05, Encryption
 * Key Size Too Short 0x0C, Insufficient Encryption 0x0F).
 */
static const char *
gatt_word(int error, uint32_t code)
{
	switch (error) {
	case 0:
		return (CLIENT_W_OK);
	case ENOENT:
		return (CLIENT_W_NO_DEVICE);
	case ENOTCONN:
		return ("not-connected");
	case ESTALE:
		return ("stale");
	case EINVAL:
		return ("bad-request");
	case EPERM:
		return ("not-allowed");
	case ETIMEDOUT:
		return ("timed-out");
	case ENXIO:
		return ("no-adapter");
	case ENETDOWN:
		return ("adapter-off");
	case EIO:
		if (code == 0x05 || code == 0x0c || code == 0x0f)
			return (CLIENT_W_NEEDS_PAIRING);
		return (CLIENT_W_DEVICE_ERROR);
	default:
		return ("failed");
	}
}

/* A 16-bit UUID as four hex digits, any other as 8-4-4-4-12 (Vol 3 B). */
static void
uuid_text(const struct engine_attr *a, char out[37])
{
	const uint8_t *b = a->uuid;
	char *p;
	int i;

	if (a->uuid16 != 0) {
		snprintf(out, 37, "%04x", a->uuid16);
		return;
	}
	for (i = 15, p = out; i >= 0; i--) {
		p += sprintf(p, "%02x", b[i]);
		if (i == 12 || i == 10 || i == 8 || i == 6)
			*p++ = '-';
	}
	*p = '\0';
}

static nvlist_t *
attr_nvl(const struct engine_attr *a)
{
	static const char *const types[] = { "", CLIENT_GATT_SERVICE, "characteristic",
	    "descriptor" };
	char uuid[37];
	nvlist_t *nvl;

	nvl = nvlist_create(0);
	nvlist_add_number(nvl, "handle", a->handle);
	nvlist_add_string(nvl, "type", a->type < nitems(types) ?
	    types[a->type] : "");
	uuid_text(a, uuid);
	nvlist_add_string(nvl, "uuid", uuid);
	if (a->type == ENGINE_ATTR_SERVICE)
		nvlist_add_number(nvl, "end", a->end);
	if (a->type == ENGINE_ATTR_CHARACTERISTIC)
		nvlist_add_number(nvl, "properties", a->props);
	if (a->hid)
		nvlist_add_bool(nvl, "closed", true);
	return (nvl);
}

static void
gatt_reply(struct clients *c, struct client *cl, const struct req *r,
    const struct daemon_event *ev)
{
	const struct engine_attr *a;
	nvlist_t *items[CLIENT_ITEMS_MAX], *nvl;
	size_t i, k, n;
	uint32_t gen;

	nvl = reply_new(r->id, gatt_word(ev->error, ev->code));
	if (ev->error == EIO && ev->code != 0)
		nvlist_add_number(nvl, "code", ev->code);
	/* libnv carries no empty binary, so an empty value has no key */
	if (ev->error == 0 && r->kind == R_GATT_READ && ev->value_len > 0)
		nvlist_add_binary(nvl, "value", ev->value, ev->value_len);
	if (ev->error == 0 && r->kind == R_GATT_LIST) {
		if ((a = daemon_gatt_attrs(c->d, r->dev, &n, &gen)) == NULL) {
			nvlist_destroy(nvl);
			nvl = reply_new(r->id, "not-connected");
		} else {
			nvlist_add_number(nvl, "generation", gen);
			for (i = r->from, k = 0; i < n &&
			    k < CLIENT_ITEMS_MAX; i++, k++)
				items[k] = attr_nvl(&a[i]);
			if (k > 0)
				nvlist_add_nvlist_array(nvl, "items",
				    (const nvlist_t * const *)items, k);
			while (k > 0)
				nvlist_destroy(items[--k]);
			if (i < n)
				nvlist_add_number(nvl, "next", i);
		}
	}
	queue(c, cl, nvl, false);
}

static void
op_gatt(struct clients *c, struct client *cl, uint64_t id,
    const nvlist_t *nvl, enum rkind kind)
{
	uint8_t dev[DAEMON_ID_SIZE];
	uint64_t gen = 0, handle = 0;
	const void *value = NULL;
	size_t len = 0;
	struct req *r;
	int error;

	if (id_parse(nvlist_get_string(nvl, "device"), dev) != 0) {
		reply(c, cl, id, "bad-request");
		return;
	}
	/* libnv carries no empty binary, so an empty value has no key */
	if (kind == R_GATT_WRITE && nvlist_exists_binary(nvl, "value")) {
		value = nvlist_get_binary(nvl, "value", &len);
		if (len > VALUE_MAX) {
			reply(c, cl, id, "bad-request");
			return;
		}
	}
	if (kind == R_GATT_READ || kind == R_GATT_WRITE) {
		gen = nvlist_get_number(nvl, "generation");
		handle = nvlist_get_number(nvl, "handle");
		if (gen == 0 || gen > UINT32_MAX || handle == 0 ||
		    handle > UINT16_MAX) {
			reply(c, cl, id, "bad-request");
			return;
		}
	}
	if ((r = req_new(c, cl, id, kind)) == NULL) {
		reply(c, cl, id, "limit");
		return;
	}
	memcpy(r->dev, dev, sizeof(r->dev));
	if (nvlist_exists_number(nvl, "from"))
		r->from = (size_t)MIN(nvlist_get_number(nvl, "from"),
		    ENGINE_ATTRS_MAX);
	if (kind == R_GATT_LIST)
		error = daemon_gatt_list(c->d, r->num, dev);
	else if (kind == R_GATT_READ)
		error = daemon_gatt_read(c->d, r->num, dev, (uint32_t)gen,
		    (uint16_t)handle);
	else
		error = daemon_gatt_write(c->d, r->num, dev, (uint32_t)gen,
		    (uint16_t)handle, value, len,
		    nvlist_get_bool(nvl, "response"));
	if (error != 0) {
		r->used = false;
		reply(c, cl, id, error == EBUSY ? "limit" : "failed");
	}
}

/* --- Watches (task F6b2b, D201) --- */

static struct cwatch *
cwatch_find(struct client *cl, const uint8_t dev[DAEMON_ID_SIZE],
    uint16_t handle)
{
	int i;

	for (i = 0; i < CLIENT_WATCHES_MAX; i++)
		if (cl->watches[i].used && cl->watches[i].handle == handle &&
		    memcmp(cl->watches[i].dev, dev, DAEMON_ID_SIZE) == 0)
			return (&cl->watches[i]);
	return (NULL);
}

/*
 * One request at a time for each handle: busy while one waits.  On for a
 * handle already watched, or off for one not watched, is ok at once.
 * The watches and the ons waiting are at most CLIENT_WATCHES_MAX.
 */
static void
op_gatt_watch(struct clients *c, struct client *cl, uint64_t id,
    const nvlist_t *nvl, enum rkind kind)
{
	uint8_t dev[DAEMON_ID_SIZE];
	uint64_t gen, handle;
	struct cwatch *w;
	struct req *r;
	bool on;
	int i, n, error;

	gen = nvlist_get_number(nvl, "generation");
	handle = nvlist_get_number(nvl, "handle");
	on = nvlist_get_bool(nvl, "on");
	if (id_parse(nvlist_get_string(nvl, "device"), dev) != 0 ||
	    handle == 0 || handle > UINT16_MAX || gen > UINT32_MAX ||
	    (on && gen == 0)) {
		reply(c, cl, id, "bad-request");
		return;
	}
	for (i = n = 0; i < CLIENT_REQUESTS_MAX; i++) {
		r = &cl->reqs[i];
		if (!r->used || r->kind != R_GATT_WATCH)
			continue;
		if (r->handle == handle &&
		    memcmp(r->dev, dev, DAEMON_ID_SIZE) == 0) {
			reply(c, cl, id, "busy");
			return;
		}
		if (r->on)
			n++;
	}
	w = cwatch_find(cl, dev, (uint16_t)handle);
	if ((on && w != NULL) || (!on && w == NULL)) {
		reply(c, cl, id, CLIENT_W_OK);
		return;
	}
	for (i = 0; i < CLIENT_WATCHES_MAX; i++)
		if (cl->watches[i].used)
			n++;
	if ((on && n >= CLIENT_WATCHES_MAX) ||
	    (r = req_new(c, cl, id, kind)) == NULL) {
		reply(c, cl, id, "limit");
		return;
	}
	memcpy(r->dev, dev, sizeof(r->dev));
	r->handle = (uint16_t)handle;
	r->on = on;
	if (!on)
		w->used = false;	/* the daemon takes it back at once */
	error = daemon_gatt_watch(c->d, r->num, dev, (uint32_t)gen,
	    (uint16_t)handle, on);
	if (error != 0) {
		r->used = false;
		reply(c, cl, id, error == EBUSY ? "limit" : "failed");
	}
}

/* An answered on becomes a watch. */
static void
cwatch_add(struct client *cl, const struct req *r)
{
	int i;

	for (i = 0; i < CLIENT_WATCHES_MAX; i++)
		if (!cl->watches[i].used) {
			cl->watches[i].used = true;
			memcpy(cl->watches[i].dev, r->dev, DAEMON_ID_SIZE);
			cl->watches[i].handle = r->handle;
			return;
		}
}

/* One message from a client. */
static void
op_watch(struct clients *c, struct client *cl, uint64_t id,
    const nvlist_t *nvl, enum rkind kind __unused)
{
	cl->watch = nvlist_get_bool(nvl, "on");
	reply(c, cl, id, CLIENT_W_OK);
}

static void
op_scan(struct clients *c, struct client *cl, uint64_t id,
    const nvlist_t *nvl, enum rkind kind __unused)
{
	struct req *r;
	int t;

	if ((t = transport_of(nvl)) < 0)
		reply(c, cl, id, "bad-request");
	else if ((r = req_new(c, cl, id, R_SCAN)) == NULL)
		reply(c, cl, id, "limit");
	else {
		/* Both engines still scan: only what is sent is chosen. */
		r->transport = t;
		if (c->scanning && c->scan_op == 0)
			r->active = true;
		scan_sync(c);
	}
}

static void
request(struct clients *c, struct client *cl, const uint8_t *buf, size_t len)
{
	const struct op *op;
	nvlist_t *nvl;
	uint64_t id;
	size_t i;

	if ((nvl = nvlist_unpack(buf, len, 0)) == NULL) {
		reply(c, cl, 0, "bad-request");
		return;
	}
	if (!nvlist_exists_number(nvl, "id") ||
	    (id = nvlist_get_number(nvl, "id")) == 0 ||
	    !nvlist_exists_string(nvl, "op")) {
		reply(c, cl, 0, "bad-request");
		goto out;
	}
	for (i = 0; i < nitems(ops); i++)
		if (strcmp(nvlist_get_string(nvl, "op"), ops[i].name) == 0)
			break;
	if (i == nitems(ops)) {
		reply(c, cl, id, "unknown-op");
		goto out;
	}
	op = &ops[i];
	if (!keys_ok(nvl, op) || (!cl->hello && op->run != op_hello) ||
	    req_by_id(cl, id) != NULL) {
		reply(c, cl, id, "bad-request");
		goto out;
	}
	if (op->level == CONTROL && cl->level != CONTROL) {
		reply(c, cl, id, "not-permitted");
		goto out;
	}
	if (nvlist_exists_string(nvl, "adapter")) {
		char addr[18];
		uint8_t a[ENGINE_ADDR_SIZE];

		daemon_addr(c->d, a);
		addr_text(a, addr);
		if (strcasecmp(nvlist_get_string(nvl, "adapter"), addr) != 0) {
			reply(c, cl, id, "no-adapter");
			goto out;
		}
	}
	op->run(c, cl, id, nvl, op->kind);
out:
	nvlist_destroy(nvl);
}

/* Clients coming and going. */

struct clients *
clients_new(int lfd, gid_t control_gid)
{
	struct clients *c;
	struct kevent k;
	int i;

	if ((c = calloc(1, sizeof(*c))) == NULL)
		return (NULL);
	c->lfd = lfd;
	c->control_gid = control_gid;
	c->next_num = 1;
	for (i = 0; i < CLIENTS_MAX; i++)
		c->cl[i].fd = -1;
	if ((c->kq = kqueue()) < 0) {
		free(c);
		return (NULL);
	}
	EV_SET(&k, lfd, EVFILT_READ, EV_ADD, 0, 0, NULL);
	if (kevent(c->kq, &k, 1, NULL, 0, NULL) != 0) {
		close(c->kq);
		free(c);
		return (NULL);
	}
	return (c);
}

void
clients_attach(struct clients *c, struct daemon *d)
{
	c->d = d;
}

int
clients_fd(const struct clients *c)
{
	return (c->kq);
}

/*
 * Its scans, pairings and connects end (client.md, section 5); its other
 * requests are let finish.
 */
static void
client_close(struct clients *c, struct client *cl)
{
	struct msg *m;
	int i;

	for (i = 0; i < CLIENT_REQUESTS_MAX; i++)
		if (cl->reqs[i].used && (cl->reqs[i].kind == R_PAIR ||
		    cl->reqs[i].kind == R_CONNECT || (cl->reqs[i].kind ==
		    R_GATT_WATCH && cl->reqs[i].on)) && c->d != NULL)
			(void)daemon_cancel(c->d, cl->reqs[i].num);
	/* Its watches end with it (F6b2b). */
	for (i = 0; i < CLIENT_WATCHES_MAX; i++)
		if (cl->watches[i].used && c->d != NULL)
			(void)daemon_gatt_watch(c->d, 0, cl->watches[i].dev, 0,
			    cl->watches[i].handle, false);
	while ((m = STAILQ_FIRST(&cl->out)) != NULL) {
		STAILQ_REMOVE_HEAD(&cl->out, next);
		free(m);
	}
	close(cl->fd);	/* also leaves the kqueue */
	memset(cl, 0, sizeof(*cl));
	cl->fd = -1;
	scan_sync(c);
}

void
clients_free(struct clients *c)
{
	int i;

	if (c == NULL)
		return;
	for (i = 0; i < CLIENTS_MAX; i++)
		if (c->cl[i].used)
			client_close(c, &c->cl[i]);
	close(c->kq);
	free(c);
}

static void
accept_all(struct clients *c)
{
	struct client *cl;
	struct kevent k;
	struct xucred xu;
	enum level level;
	bool cut;
	int fd, i, used;

	while ((fd = accept4(c->lfd, NULL, NULL,
	    SOCK_NONBLOCK | SOCK_CLOEXEC)) >= 0) {
		for (i = 0, used = 0; i < CLIENTS_MAX; i++)
			if (c->cl[i].used)
				used++;
		if (used == CLIENTS_MAX) {
			log_msg(LOG_WARNING, "client: too many clients");
			close(fd);
			continue;
		}
		if (PEER_CRED(fd, &xu) != 0) {
			log_msg(LOG_WARNING, "client: no credentials: %m");
			close(fd);
			continue;
		}
		level = level_of(&xu, c->control_gid, &cut);
		/* Section 9: the last places are kept for Control. */
		if (level == VIEW &&
		    used >= CLIENTS_MAX - CLIENTS_CONTROL_KEPT) {
			log_msg(LOG_WARNING, "client: uid %u refused: the "
			    "last %d places are kept for Control",
			    (unsigned)xu.cr_uid, CLIENTS_CONTROL_KEPT);
			close(fd);
			continue;
		}
		if (cut)
			log_msg(LOG_NOTICE, "client: uid %u has View: %d "
			    "groups came, the most the kernel passes, "
			    "without bluetooth; newgrp bluetooth puts it "
			    "first", (unsigned)xu.cr_uid, XU_NGROUPS);
		for (i = 0; i < CLIENTS_MAX && c->cl[i].used; i++)
			;
		EV_SET(&k, fd, EVFILT_READ, EV_ADD, 0, 0, NULL);
		if (kevent(c->kq, &k, 1, NULL, 0, NULL) != 0) {
			close(fd);
			continue;
		}
		cl = &c->cl[i];
		memset(cl, 0, sizeof(*cl));
		cl->used = true;
		cl->fd = fd;
		cl->level = level;
		STAILQ_INIT(&cl->out);
	}
}

/* Pieces until one with MSG_EOR; no room is given for descriptors. */
static void
receive(struct clients *c, struct client *cl)
{
	struct msghdr mh;
	struct iovec iov;
	ssize_t n;
	int count;

	for (count = 0; count < READS_MAX && !cl->dead; ) {
		if (cl->inlen == sizeof(cl->in)) {
			log_msg(LOG_WARNING, "client: message too long");
			cl->dead = true;
			return;
		}
		memset(&mh, 0, sizeof(mh));
		iov.iov_base = cl->in + cl->inlen;
		iov.iov_len = sizeof(cl->in) - cl->inlen;
		mh.msg_iov = &iov;
		mh.msg_iovlen = 1;
		if ((n = recvmsg(cl->fd, &mh, MSG_DONTWAIT)) < 0) {
			if (errno != EAGAIN && errno != EINTR)
				cl->dead = true;
			return;
		}
		if (n == 0) {
			cl->dead = true;
			return;
		}
		cl->inlen += (size_t)n;
		if ((mh.msg_flags & MSG_EOR) == 0)
			continue;
		request(c, cl, cl->in, cl->inlen);
		cl->inlen = 0;
		count++;
	}
}

static struct client *
by_fd(struct clients *c, int fd)
{
	int i;

	for (i = 0; i < CLIENTS_MAX; i++)
		if (c->cl[i].used && c->cl[i].fd == fd)
			return (&c->cl[i]);
	return (NULL);
}

void
clients_run(struct clients *c)
{
	struct timespec zero = { 0, 0 };
	struct kevent k[16];
	struct client *cl;
	int i, n;

	while ((n = kevent(c->kq, NULL, 0, k, 16, &zero)) > 0) {
		for (i = 0; i < n; i++) {
			if ((int)k[i].ident == c->lfd) {
				accept_all(c);
				continue;
			}
			if ((cl = by_fd(c, (int)k[i].ident)) == NULL)
				continue;
			if (k[i].filter == EVFILT_WRITE)
				flush(c, cl);
			else
				receive(c, cl);
		}
		if (n < 16)
			break;
	}
	for (i = 0; i < CLIENTS_MAX; i++)
		if (c->cl[i].used && c->cl[i].dead)
			client_close(c, &c->cl[i]);
}

/* The daemon's events. */

void
clients_event(void *arg, const struct daemon_event *ev)
{
	struct clients *c = arg;
	struct client *cl;
	struct req *r;
	nvlist_t *nvl;
	int i, j;

	switch (ev->kind) {
	case DAEMON_REPLY:
		if (c->scan_op != 0 && ev->req == c->scan_op) {
			c->scan_op = 0;
			if (c->scan_op_on && ev->error == 0) {
				c->scanning = true;
				scans_active(c);
			} else if (c->scan_op_on)
				scans_end(c, error_word(ev->error));
			else if (ev->error == 0)
				c->scanning = false;
			scan_sync(c);
			break;
		}
		if ((r = req_by_num(c, ev->req, &cl)) == NULL)
			break;
		if (r->kind == R_GATT_WATCH && r->on && ev->error == 0)
			cwatch_add(cl, r);
		if (r->kind == R_GATT_LIST || r->kind == R_GATT_READ ||
		    r->kind == R_GATT_WRITE || r->kind == R_GATT_WATCH) {
			gatt_reply(c, cl, r, ev);
			r->used = false;
			break;
		}
		if (ev->warning == DAEMON_W_KEYBOARD_WITHOUT_CODE) {
			const char *w[] = { "keyboard-without-code" };

			nvl = reply_new(r->id, error_word(ev->error));
			nvlist_add_string_array(nvl, "warnings", w, 1);
			queue(c, cl, nvl, false);
		} else
			reply(c, cl, r->id, error_word(ev->error));
		r->used = false;
		break;
	case DAEMON_FOUND:
		for (i = 0; i < CLIENTS_MAX; i++)
			for (j = 0; j < CLIENT_REQUESTS_MAX; j++) {
				r = &c->cl[i].reqs[j];
				if (!c->cl[i].used || !r->used ||
				    r->kind != R_SCAN || !r->active)
					continue;
				if ((r->transport == DAEMON_T_CLASSIC &&
				    !ev->device.classic) ||
				    (r->transport == DAEMON_T_LE &&
				    !ev->device.le))
					break;	/* its one scan: not sent */
				nvl = device_nvl(c, &ev->device, true);
				nvlist_add_string(nvl, "event", CLIENT_EV_FOUND);
				queue(c, &c->cl[i], nvl, true);
				break;
			}
		break;
	case DAEMON_QUESTION:
		if ((r = req_by_num(c, ev->req, &cl)) == NULL)
			break;
		if (ev->question == ENGINE_Q_ENTER_PIN) {
			nvl = nvlist_create(0);
			nvlist_add_string(nvl, "event", CLIENT_EV_QUESTION);
			nvlist_add_number(nvl, "id", r->id);
			nvlist_add_string(nvl, "kind", CLIENT_Q_ENTER_PIN);
			nvlist_add_number(nvl, "seconds",
			    ev->seconds > 0 ? (uint64_t)ev->seconds : 0);
			queue(c, cl, nvl, false);	/* never dropped */
			break;
		}
		if (ev->question != ENGINE_Q_SHOW_CODE &&
		    ev->question != ENGINE_Q_COMPARE &&
		    ev->question != ENGINE_Q_INCOMING)
			break;
		{
			char code[8], text[CLIENT_NAME_MAX + 1], addr[18];

			nvl = nvlist_create(0);
			nvlist_add_string(nvl, "event", CLIENT_EV_QUESTION);
			nvlist_add_number(nvl, "id", r->id);
			nvlist_add_string(nvl, "kind",
			    ev->question == ENGINE_Q_INCOMING ?
			    CLIENT_Q_INCOMING :
			    ev->question == ENGINE_Q_COMPARE ?
			    CLIENT_Q_COMPARE : CLIENT_Q_SHOW_CODE);
			if (ev->question != ENGINE_Q_INCOMING) {
				(void)snprintf(code, sizeof(code), "%06u",
				    ev->code % 1000000);
				nvlist_add_string(nvl, "code", code);
			}
			/* Who asks: for pair-incoming above all (G14). */
			if (ev->question != ENGINE_Q_SHOW_CODE) {
				client_clean_name(ev->device.name,
				    ev->device.name_len, text);
				nvlist_add_string(nvl, "name", text);
				addr_text(ev->device.addr, addr);
				nvlist_add_string(nvl, "address", addr);
			}
			nvlist_add_number(nvl, "seconds",
			    ev->seconds > 0 ? (uint64_t)ev->seconds : 0);
			queue(c, cl, nvl, false);	/* never dropped */
		}
		break;
	case DAEMON_DEVICE:
		for (i = 0; i < CLIENTS_MAX; i++) {
			if (!c->cl[i].used || !c->cl[i].watch)
				continue;
			if (ev->removed) {
				char text[2 * DAEMON_ID_SIZE + 1];

				nvl = nvlist_create(0);
				id_text(ev->device.id, text);
				nvlist_add_string(nvl, "device", text);
				nvlist_add_bool(nvl, "removed", true);
			} else
				nvl = device_nvl(c, &ev->device, false);
			nvlist_add_string(nvl, "event", CLIENT_EV_DEVICE);
			if (ev->warning == DAEMON_W_KEY_REFUSED) {
				const char *w[] = { "key-refused" };

				nvlist_add_string_array(nvl, "warnings", w, 1);
			} else if (ev->warning == DAEMON_W_ABILITIES_CHANGED) {
				const char *w[] = { "abilities-changed" };

				nvlist_add_string_array(nvl, "warnings", w, 1);
			}
			queue(c, &c->cl[i], nvl, true);
		}
		break;
	case DAEMON_VALUE:
		/* Only to its watchers; dropped for a slow one (F6b2b). */
		for (i = 0; i < CLIENTS_MAX; i++) {
			char text[2 * DAEMON_ID_SIZE + 1];

			if (!c->cl[i].used || cwatch_find(&c->cl[i],
			    ev->device.id, ev->handle) == NULL)
				continue;
			nvl = nvlist_create(0);
			nvlist_add_string(nvl, "event", CLIENT_EV_VALUE);
			id_text(ev->device.id, text);
			nvlist_add_string(nvl, "device", text);
			nvlist_add_number(nvl, "handle", ev->handle);
			/* libnv carries no empty binary: no key */
			if (ev->value_len > 0)
				nvlist_add_binary(nvl, "value", ev->value,
				    ev->value_len);
			queue(c, &c->cl[i], nvl, true);
		}
		break;
	case DAEMON_GATT_ENDED:
	case DAEMON_GATT_CHANGED:
		/* Each client that watched it, once; never dropped. */
		for (i = 0; i < CLIENTS_MAX; i++) {
			char text[2 * DAEMON_ID_SIZE + 1];
			bool any = false;

			if (!c->cl[i].used)
				continue;
			for (j = 0; j < CLIENT_WATCHES_MAX; j++)
				if (c->cl[i].watches[j].used &&
				    memcmp(c->cl[i].watches[j].dev,
				    ev->device.id, DAEMON_ID_SIZE) == 0) {
					c->cl[i].watches[j].used = false;
					any = true;
				}
			if (!any)
				continue;
			nvl = nvlist_create(0);
			nvlist_add_string(nvl, "event",
			    ev->kind == DAEMON_GATT_CHANGED ?
			    CLIENT_EV_GATT_CHANGED : CLIENT_EV_GATT_ENDED);
			id_text(ev->device.id, text);
			nvlist_add_string(nvl, "device", text);
			queue(c, &c->cl[i], nvl, false);
		}
		break;
	case DAEMON_ADAPTER:
		/* Scans end with the adapter, or when it is turned off. */
		if (ev->removed) {
			c->scanning = false;
			scans_end(c, "no-adapter");
		} else if (!ev->adapter.on) {
			scans_end(c, "adapter-off");
			scan_sync(c);
		}
		for (i = 0; i < CLIENTS_MAX; i++) {
			if (!c->cl[i].used || !c->cl[i].watch)
				continue;
			if (ev->removed) {
				char addr[18];

				nvl = nvlist_create(0);
				addr_text(ev->adapter.addr, addr);
				nvlist_add_string(nvl, "address", addr);
				nvlist_add_bool(nvl, "removed", true);
			} else
				nvl = adapter_nvl(&ev->adapter);
			nvlist_add_string(nvl, "event", CLIENT_EV_ADAPTER);
			queue(c, &c->cl[i], nvl, true);
		}
		break;
	}
}
