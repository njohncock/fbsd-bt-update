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


#include <sys/param.h>

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "fake_le.h"
#include "classic.h"
#include "le.h"

#define	QUEUE_MAX	256

struct le {
	engine_event_cb		*fn;
	void			*arg;
	int			 pipe[2];
	struct engine_event	 q[QUEUE_MAX];
	int			 nq;
	uint32_t		 node_id;
	char			 name[ENGINE_NAME_MAX + 1];
};

struct fake	fake;
static struct le *the;

void
fake_reset(void)
{
	memset(&fake, 0, sizeof(fake));
	fake.classic_ssp = -1;
	fake.addr[0] = 0xcc;	/* "001122aabbcc" */
	fake.addr[1] = 0xbb;
	fake.addr[2] = 0xaa;
	fake.addr[3] = 0x22;
	fake.addr[4] = 0x11;
	fake.addr[5] = 0x00;
	fake.node_id = fake.now_id = 0x10;
}

void
fake_event(const struct engine_event *ev)
{
	if (the == NULL || the->nq == QUEUE_MAX)
		abort();
	the->q[the->nq++] = *ev;
	(void)write(the->pipe[1], "", 1);
}

struct le *
le_new(const char *adapter, uint32_t req, engine_event_cb *fn, void *arg)
{
	struct le *l;

	(void)adapter;
	fake.nnew++;
	if (fake.new_error != 0) {
		errno = fake.new_error;
		return (NULL);
	}
	if ((l = calloc(1, sizeof(*l))) == NULL)
		return (NULL);
	if (pipe2(l->pipe, O_NONBLOCK) != 0) {
		free(l);
		return (NULL);
	}
	l->fn = fn;
	l->arg = arg;
	l->node_id = fake.node_id;
	(void)strlcpy(l->name, "host (ubt0)", sizeof(l->name));
	the = l;
	fake.live = true;
	fake.start_req = req;
	return (l);
}

void
le_free(struct le *l)
{
	close(l->pipe[0]);
	close(l->pipe[1]);
	free(l);
	the = NULL;
	fake.live = false;
	fake.nfree++;
}

uint32_t
le_node_id(const struct le *l)
{
	return (l->node_id);
}

int
le_adapter_id(const char *adapter, uint32_t *id)
{
	(void)adapter;
	fake.nid++;
	if (fake.id_error != 0)
		return (fake.id_error);
	*id = fake.now_id;
	return (0);
}

int
le_ready(struct le *l, bool *ready)
{
	(void)l;
	fake.nready++;
	if (fake.ready_error != 0)
		return (fake.ready_error);
	*ready = !fake.reset;
	return (0);
}

int
le_fd(const struct le *l)
{
	return (l->pipe[0]);
}

void
le_addr(const struct le *l, uint8_t addr[ENGINE_ADDR_SIZE])
{
	(void)l;
	memcpy(addr, fake.addr, ENGINE_ADDR_SIZE);
}

void
le_run(struct le *l)
{
	struct engine_event q[QUEUE_MAX];
	char buf[QUEUE_MAX];
	int i, n;

	while (read(l->pipe[0], buf, sizeof(buf)) > 0)
		;
	n = l->nq;
	memcpy(q, l->q, (size_t)n * sizeof(q[0]));
	l->nq = 0;
	for (i = 0; i < n; i++)
		l->fn(l->arg, &q[i]);
}

int
le_scan(struct le *l, uint32_t req, bool on)
{
	(void)l;
	fake.nscan++;
	fake.scan_req = req;
	fake.scan_on = on;
	return (0);
}

int
le_connect(struct le *l, uint32_t req, const struct engine_device *d)
{
	(void)l;
	if (d == NULL || d->dev == 0)
		return (EINVAL);
	if (fake.connect_error != 0)
		return (fake.connect_error);
	fake.nconnect++;
	fake.connect_req = req;
	fake.connect_dev = *d;
	return (0);
}

int
le_reconnect_set(struct le *l, uint32_t req, const struct engine_device *devs,
    size_t n)
{
	(void)l;
	if (n > 32)
		return (EINVAL);
	fake.nreconnect++;
	fake.reconnect_req = req;
	fake.nlist = n;
	memset(fake.list, 0, sizeof(fake.list));
	if (n > 0)
		memcpy(fake.list, devs, n * sizeof(devs[0]));
	return (0);
}

int
le_pair(struct le *l, uint32_t req, const struct engine_device *d,
    bool can_show)
{
	(void)l;
	if (fake.pair_error != 0)
		return (fake.pair_error);
	fake.npair++;
	fake.pair_req = req;
	fake.pair_dev = *d;
	fake.pair_can_show = can_show;
	return (0);
}

int
le_answer(struct le *l, uint32_t req, bool yes)
{
	(void)l;
	fake.nanswer++;
	fake.answer_req = req;
	fake.answer_yes = yes;
	return (0);
}

int
le_hid_send(struct le *l, uint32_t req, uint32_t dev, int index,
    const uint8_t *report, size_t len)
{
	struct fake_send *s;

	(void)l;
	if (fake.nsend == FAKE_MAX || len > ENGINE_HID_MAX)
		return (EINVAL);
	s = &fake.send[fake.nsend++];
	s->req = req;
	s->dev = dev;
	s->index = index;
	s->len = len;
	memcpy(s->data, report, len);
	return (0);
}

int
le_gatt_list(struct le *l, uint32_t req, uint32_t dev)
{
	(void)l;
	fake.ngatt_list++;
	fake.gatt_list_req = req;
	fake.gatt_list_dev = dev;
	return (0);
}

const struct engine_attr *
le_gatt_attrs(const struct le *l, uint32_t dev, size_t *n, uint32_t *gen)
{
	(void)l;
	(void)dev;
	if (fake.gen == 0)
		return (NULL);
	*n = fake.nattrs;
	*gen = fake.gen;
	return (fake.attrs);
}

int
le_gatt_read(struct le *l, uint32_t req, uint32_t dev, uint32_t gen,
    uint16_t handle)
{
	(void)l;
	fake.ngatt_read++;
	fake.gatt_read_req = req;
	fake.gatt_read_dev = dev;
	fake.gatt_read_gen = gen;
	fake.gatt_read_handle = handle;
	return (0);
}

int
le_gatt_write(struct le *l, uint32_t req, uint32_t dev, uint32_t gen,
    uint16_t handle, const uint8_t *value, size_t len, bool response)
{
	(void)l;
	fake.ngatt_write++;
	fake.gatt_write_req = req;
	fake.gatt_write_dev = dev;
	fake.gatt_write_gen = gen;
	fake.gatt_write_handle = handle;
	fake.gatt_write_len = len < sizeof(fake.gatt_write_value) ? len :
	    sizeof(fake.gatt_write_value);
	if (fake.gatt_write_len > 0)
		memcpy(fake.gatt_write_value, value, fake.gatt_write_len);
	fake.gatt_write_response = response;
	return (0);
}

int
le_gatt_watch(struct le *l, uint32_t req, uint32_t dev, uint32_t gen,
    uint16_t handle, bool on)
{
	(void)l;
	if (on) {
		if (fake.gatt_watch_ret != 0)
			return (fake.gatt_watch_ret);
		fake.ngatt_watch_on++;
	} else
		fake.ngatt_watch_off++;
	fake.gatt_watch_req = req;
	fake.gatt_watch_dev = dev;
	fake.gatt_watch_gen = gen;
	fake.gatt_watch_handle = handle;
	return (0);
}

int
le_set_name(struct le *l, const char *name)
{
	if (name == NULL || strlen(name) > ENGINE_NAME_MAX)
		return (EINVAL);
	(void)strlcpy(fake.name, name, sizeof(fake.name));
	(void)strlcpy(l->name, name, sizeof(l->name));
	return (0);
}

const char *
le_name(const struct le *l)
{
	return (l->name);
}

int
le_cancel(struct le *l, uint32_t req)
{
	(void)l;
	fake.ncancel++;
	fake.cancel_req = req;
	return (0);
}

int
le_cache_set(struct le *l, uint32_t dev, const uint8_t *cache, size_t len)
{
	int i, f = -1;

	(void)l;
	if (dev == 0 || len > ENGINE_CACHE_MAX) {
		errno = EINVAL;
		return (-1);
	}
	fake.ncache_set++;
	for (i = 0; i < 8; i++) {
		if (fake.caches[i].dev == dev)
			break;
		if (fake.caches[i].dev == 0 && f < 0)
			f = i;
	}
	if (i == 8 && (i = f) < 0) {
		errno = ENOSPC;
		return (-1);
	}
	fake.caches[i].dev = len > 0 ? dev : 0;
	fake.caches[i].len = len;
	if (len > 0)
		memcpy(fake.caches[i].buf, cache, len);
	return (0);
}

size_t
le_cache_get(struct le *l, uint32_t dev, uint8_t *buf)
{
	int i;

	(void)l;
	for (i = 0; i < 8; i++)
		if (fake.caches[i].dev == dev && dev != 0) {
			memcpy(buf, fake.caches[i].buf, fake.caches[i].len);
			return (fake.caches[i].len);
		}
	return (0);
}

int
le_disconnect(struct le *l, uint32_t req, uint32_t dev)
{
	(void)l;
	if (dev == 0)
		return (EINVAL);
	fake.ndisconnect++;
	fake.disconnect_req = req;
	fake.disconnect_dev = dev;
	return (0);
}

/* --- The Classic engine (task G2a) --- */

struct classic {
	int	pipe[2];	/* never readable: events come through le's */
};

struct classic *
classic_new(const char *adapter, uint32_t req, engine_event_cb *fn,
    void *arg)
{
	struct classic *c;

	(void)adapter;
	(void)fn;
	(void)arg;
	fake.nclassic_new++;
	if (fake.classic_new_error != 0) {
		errno = fake.classic_new_error;
		return (NULL);
	}
	if ((c = calloc(1, sizeof(*c))) == NULL)
		return (NULL);
	if (pipe2(c->pipe, O_NONBLOCK) != 0) {
		free(c);
		return (NULL);
	}
	fake.classic_live = true;
	fake.classic_start_req = req;
	if (!fake.classic_hold) {
		struct engine_event e;

		memset(&e, 0, sizeof(e));
		e.kind = ENGINE_DONE;
		e.req = req;
		fake_event(&e);
	}
	return (c);
}

void
classic_free(struct classic *c)
{
	if (c == NULL)
		return;
	close(c->pipe[0]);
	close(c->pipe[1]);
	free(c);
	fake.classic_live = false;
	fake.nclassic_free++;
}

int
classic_fd(const struct classic *c)
{
	return (c->pipe[0]);
}

void
classic_run(struct classic *c)
{
	(void)c;
}

int
classic_scan(struct classic *c, uint32_t req, bool on)
{
	(void)c;
	fake.nclassic_scan++;
	fake.classic_scan_req = req;
	fake.classic_scan_on = on;
	return (0);
}

int
classic_pair(struct classic *c, uint32_t req, uint32_t dev,
    const uint8_t addr[6], bool can_show)
{
	(void)c;
	fake.nclassic_pair++;
	fake.classic_pair_can_show = can_show;
	fake.classic_pair_req = req;
	fake.classic_pair_dev = dev;
	memcpy(fake.classic_pair_addr, addr, 6);
	return (0);
}

int
classic_pair_incoming(struct classic *c, uint32_t req, int seconds,
    bool can_show)
{
	(void)c;
	fake.nclassic_incoming++;
	fake.classic_incoming_seconds = seconds;
	fake.classic_pair_can_show = can_show;
	fake.classic_pair_req = req;
	fake.classic_pair_dev = 0;
	return (0);
}

int
classic_answer(struct classic *c, uint32_t req, bool yes)
{
	(void)c;
	if (req != fake.classic_pair_req)
		return (ENOENT);
	fake.nclassic_answer++;
	fake.classic_answer_yes = yes;
	return (0);
}

int
classic_pin(struct classic *c, uint32_t req, const char *pin, size_t len)
{
	(void)c;
	if (req != fake.classic_pair_req)
		return (ENOENT);
	if (len > 16)
		return (EINVAL);
	fake.nclassic_pin++;
	memset(fake.classic_pin, 0, sizeof(fake.classic_pin));
	if (pin != NULL)
		memcpy(fake.classic_pin, pin, len);
	return (0);
}

void
classic_ssp(struct classic *c, bool on)
{
	(void)c;
	fake.classic_ssp = on ? 1 : 0;
}

int
classic_cancel(struct classic *c, uint32_t req)
{
	(void)c;
	if (req != fake.classic_pair_req)
		return (ENOENT);
	fake.nclassic_cancel++;
	return (0);
}

void
classic_keys(struct classic *c, const struct classic_key *k, size_t n)
{
	(void)c;
	fake.nclassic_keys++;
	fake.classic_nkeys = n;
	if (n > 0) {
		memcpy(fake.classic_key_addr, k[0].addr, 6);
		memcpy(fake.classic_key, k[0].key, 16);
	}
}

/* G7b part 4a */
void
classic_local(struct classic *c, const uint8_t addr[6])
{

	(void)c;
	memcpy(fake.classic_local, addr, 6);
	fake.nclassic_local++;
}

int
classic_connect(struct classic *c, uint32_t req, uint32_t dev,
    const uint8_t addr[6])
{

	(void)c;
	fake.nclassic_connect++;
	fake.classic_connect_req = req;
	fake.classic_connect_dev = dev;
	memcpy(fake.classic_connect_addr, addr, 6);
	return (0);
}

ssize_t
classic_sdp_get(const struct classic *c, uint32_t dev, uint8_t *buf,
    size_t size, struct engine_pnp *pnp)
{

	(void)c;
	(void)dev;
	if (fake.classic_sdp_len == 0) {
		errno = ENOENT;
		return (-1);
	}
	if (fake.classic_sdp_len > size) {
		errno = ENOSPC;
		return (-1);
	}
	memcpy(buf, fake.classic_sdp, fake.classic_sdp_len);
	*pnp = fake.classic_pnp;
	return ((ssize_t)fake.classic_sdp_len);
}

int
classic_sdp_set(struct classic *c, uint32_t dev, const uint8_t addr[6],
    const uint8_t *buf, size_t len, const struct engine_pnp *pnp)
{

	(void)c;
	(void)buf;
	if (addr != NULL)
		memcpy(fake.classic_sdp_set_addr, addr, 6);
	else
		memset(fake.classic_sdp_set_addr, 0, 6);
	fake.nclassic_sdp_set++;
	fake.classic_sdp_set_dev = dev;
	fake.classic_sdp_set_len = len;
	if (pnp != NULL)
		fake.classic_sdp_set_pnp = *pnp;
	else
		memset(&fake.classic_sdp_set_pnp, 0,
		    sizeof(fake.classic_sdp_set_pnp));
	return (0);
}

/* G7b part 4b */
int
classic_hid_send(struct classic *c, uint32_t req, uint32_t dev,
    const uint8_t *report, size_t len)
{

	(void)c;
	fake.nclassic_send++;
	fake.classic_send_req = req;
	fake.classic_send_dev = dev;
	fake.classic_send_len = MIN(len, sizeof(fake.classic_send));
	memcpy(fake.classic_send, report, fake.classic_send_len);
	return (0);
}

static int
classic_ask(uint32_t req, uint32_t dev, bool get, uint8_t type, uint8_t id,
    const uint8_t *data, size_t len)
{

	fake.nclassic_ask++;
	fake.classic_ask_req = req;
	fake.classic_ask_dev = dev;
	fake.classic_ask_get = get;
	fake.classic_ask_type = type;
	fake.classic_ask_id = id;
	fake.classic_ask_len = MIN(len, sizeof(fake.classic_ask_data));
	if (len > 0)
		memcpy(fake.classic_ask_data, data, fake.classic_ask_len);
	return (fake.classic_ask_error);
}

int
classic_hid_get(struct classic *c, uint32_t req, uint32_t dev, uint8_t type,
    uint8_t id)
{

	(void)c;
	return (classic_ask(req, dev, true, type, id, NULL, 0));
}

int
classic_hid_set(struct classic *c, uint32_t req, uint32_t dev, uint8_t type,
    const uint8_t *data, size_t len)
{

	(void)c;
	return (classic_ask(req, dev, false, type, 0, data, len));
}

int
classic_disconnect(struct classic *c, uint32_t req, uint32_t dev)
{

	(void)c;
	fake.nclassic_disconnect++;
	fake.classic_disconnect_req = req;
	fake.classic_disconnect_dev = dev;
	return (0);
}

int
classic_unplug(struct classic *c, uint32_t req, uint32_t dev)
{

	(void)c;
	fake.nclassic_unplug++;
	fake.classic_unplug_req = req;
	fake.classic_unplug_dev = dev;
	return (0);
}

