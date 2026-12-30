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
 * Input devices through /dev/bthid, as hid.h describes.  Section numbers
 * are those of docs/bthid.md.
 */

#include <sys/types.h>
#include <sys/event.h>
#include <sys/ioctl.h>
#include <sys/nv.h>

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>

#include <dev/hid/bthid.h>

#include "hid.h"
#include "hid_release.h"
#include "log.h"
#include "priv.h"

#define	SOURCE_USB	2	/* PnP ID Vendor ID Source, the USB-IF */

/* The last input report of one report ID, for releasing (section 6). */
struct last {
	uint16_t	len;		/* 0: none yet */
	uint8_t		data[ENGINE_HID_MAX];
};

enum state {
	S_ATTACHING,		/* created; READY not yet read */
	S_READY,
};

struct inst {
	bool		used;
	uint32_t	dev;
	int		index;
	int		fd;
	enum state	state;
	bool		link;		/* the link is up */
	uint16_t	vendor, product, version;
	uint16_t	map_len;
	uint8_t		map[BTHID_MAX_DESCRIPTOR];	/* G7b: Classic's */
	size_t		out_len;	/* the newest output report */
	uint8_t		out[BTHID_MAX_REPORT];
	bool		rel_ok;		/* the map passed hid_release_check() */
	struct hid_release_info rel;
	struct last	*last;		/* one for each of rel.input */
};

struct hid {
	int		 kq;
	hid_send_fn	*send;
	hid_ask_fn	*ask;		/* NULL: SET and GET not supported */
	void		*arg;
	struct inst	 inst[HID_INSTANCES_MAX];
};

static int
real_ioctl(int fd, unsigned long cmd, void *arg)
{
	return (ioctl(fd, cmd, arg));
}

#ifdef HID_TESTING
int	(*hid_open)(int *fd) = priv_bthid_open;
int	(*hid_ioctl)(int fd, unsigned long cmd, void *arg) = real_ioctl;
#define	OPEN(fd)		hid_open(fd)
#define	IOCTL(fd, c, a)		hid_ioctl(fd, c, a)
#else
#define	OPEN(fd)		priv_bthid_open(fd)
#define	IOCTL(fd, c, a)		real_ioctl(fd, c, a)
#endif

struct hid *
hid_new(int kq, hid_send_fn *send, void *arg)
{
	struct hid *h;
	int i;

	if ((h = calloc(1, sizeof(*h))) == NULL)
		return (NULL);
	h->kq = kq;
	h->send = send;
	h->arg = arg;
	for (i = 0; i < HID_INSTANCES_MAX; i++)
		h->inst[i].fd = -1;
	return (h);
}

/* Closing the descriptor ends the instance (section 2). */
static void
inst_close(struct inst *in)
{
	if (in->fd >= 0)
		close(in->fd);	/* also leaves the kqueue */
	free(in->last);
	memset(in, 0, sizeof(*in));
	in->fd = -1;
}

void
hid_free(struct hid *h)
{
	int i;

	if (h == NULL)
		return;
	for (i = 0; i < HID_INSTANCES_MAX; i++)
		if (h->inst[i].used)
			inst_close(&h->inst[i]);
	free(h);
}

static struct inst *
find(struct hid *h, uint32_t dev, int index)
{
	int i;

	for (i = 0; i < HID_INSTANCES_MAX; i++)
		if (h->inst[i].used && h->inst[i].dev == dev &&
		    h->inst[i].index == index)
			return (&h->inst[i]);
	return (NULL);
}

static int
set_link(struct inst *in, bool up)
{
	uint32_t v = up ? 1 : 0;

	if (IOCTL(in->fd, BTHID_SET_LINK, &v) != 0) {
		log_msg(LOG_WARNING, "bthid: set link %u: %m", v);
		return (errno);
	}
	in->link = up;
	return (0);
}

/*
 * A name for the kernel and the log: printable ASCII, anything else '?',
 * as the kernel itself makes it (bthid_printable(), D131).
 */
static void
make_name(const uint8_t *name, size_t len, char out[BTHID_MAX_NAME + 1])
{
	size_t i, n;

	n = 0;
	for (i = 0; i < len && n < BTHID_MAX_NAME; i++)
		out[n++] = name[i] >= 0x20 && name[i] < 0x7f ?
		    (char)name[i] : '?';
	if (n == 0) {
		(void)strlcpy(out, "Bluetooth device", BTHID_MAX_NAME + 1);
		return;
	}
	out[n] = '\0';
}

static int
create(struct hid *h, struct inst *in, const char *device_id,
    const uint8_t *name, size_t name_len)
{
	char text[BTHID_MAX_NAME + 1];
	struct bthid_create c;
	struct bthid_info info;
	struct kevent k;
	nvlist_t *nvl;
	void *packed;
	size_t len;
	int error, fd;

	if ((error = OPEN(&fd)) != 0) {
		log_msg(LOG_ERR, "bthid: open: %s", strerror(error));
		return (error);
	}
	memset(&info, 0, sizeof(info));
	if (IOCTL(fd, BTHID_GET_INFO, &info) != 0) {
		error = errno;
		log_msg(LOG_ERR, "bthid: get info: %m");
		close(fd);
		return (error);
	}
	if (info.version != BTHID_VERSION) {
		log_msg(LOG_ERR, "bthid: interface version %u, not %u",
		    info.version, BTHID_VERSION);
		close(fd);
		return (EPROTONOSUPPORT);
	}
	if (in->map_len > info.max_descriptor) {
		log_msg(LOG_ERR, "bthid: descriptor of %u bytes is too long",
		    in->map_len);
		close(fd);
		return (E2BIG);
	}
	make_name(name, name_len, text);
	nvl = nvlist_create(0);
	nvlist_add_string(nvl, BTHID_KEY_NAME, text);
	nvlist_add_string(nvl, BTHID_KEY_DEVICE_ID, device_id);
	nvlist_add_binary(nvl, BTHID_KEY_DESCRIPTOR, in->map, in->map_len);
	if (in->vendor != 0 || in->product != 0 || in->version != 0) {
		nvlist_add_number(nvl, BTHID_KEY_VENDOR, in->vendor);
		nvlist_add_number(nvl, BTHID_KEY_PRODUCT, in->product);
		nvlist_add_number(nvl, BTHID_KEY_VERSION, in->version);
	}
	packed = nvlist_pack(nvl, &len);
	nvlist_destroy(nvl);
	if (packed == NULL) {
		close(fd);
		return (ENOMEM);
	}
	memset(&c, 0, sizeof(c));
	c.version = BTHID_VERSION;
	c.length = (uint32_t)len;
	c.data = (uint64_t)(uintptr_t)packed;
	error = IOCTL(fd, BTHID_CREATE, &c) != 0 ? errno : 0;
	free(packed);
	if (error != 0) {
		log_msg(LOG_ERR, "bthid: create %s: %s", device_id,
		    strerror(error));
		close(fd);
		return (error);
	}
	EV_SET(&k, fd, EVFILT_READ, EV_ADD, 0, 0, NULL);
	if (kevent(h->kq, &k, 1, NULL, 0, NULL) != 0) {
		error = errno;
		close(fd);
		return (error);
	}
	in->fd = fd;
	in->state = S_ATTACHING;
	in->link = true;	/* the link starts out connected (4) */
	log_msg(LOG_INFO, "bthid: created %s, \"%s\"", device_id, text);
	return (0);
}

/*
 * Whether held keys can be released for this map, and room for the last
 * report of each input report ID.  If not, the device works as before
 * and nothing is released (D141).
 */
static void
release_setup(struct inst *in, const char *device_id)
{
	int error;

	error = hid_release_check(in->map, in->map_len, &in->rel);
	if (error == 0 && in->rel.ninput > 0 &&
	    (in->last = calloc((size_t)in->rel.ninput,
	    sizeof(*in->last))) == NULL)
		error = ENOMEM;
	if (error != 0) {
		log_msg(LOG_WARNING, "bthid: %s: held keys will not be "
		    "released: %s", device_id, error == EINVAL ?
		    "Report Map not understood" : strerror(error));
		return;
	}
	in->rel_ok = in->last != NULL;
}

/* Keeps a report as the last of its report ID. */
static void
release_keep(struct inst *in, const uint8_t *report, size_t len)
{
	uint8_t id;
	int j;

	if (!in->rel_ok || len > sizeof(in->last[0].data))
		return;
	id = in->rel.ids ? report[0] : 0;
	for (j = 0; j < in->rel.ninput; j++)
		if (in->rel.input[j] == id) {
			memcpy(in->last[j].data, report, len);
			in->last[j].len = (uint16_t)len;
			return;
		}
}

/* Writes what lets go of everything held (section 6). */
static void
release_all(struct inst *in)
{
	uint8_t out[ENGINE_HID_MAX];
	struct last *l;
	int j;

	if (!in->rel_ok)
		return;
	for (j = 0; j < in->rel.ninput; j++) {
		l = &in->last[j];
		if (l->len == 0 || !hid_release_report(in->map, in->map_len,
		    &in->rel, l->data, l->len, out))
			continue;
		if (write(in->fd, out, l->len) < 0) {
			log_msg(LOG_WARNING, "bthid: release: %m");
			return;
		}
		memcpy(l->data, out, l->len);
	}
}

int
hid_attach(struct hid *h, uint32_t dev, const char *device_id,
    const uint8_t *name, size_t name_len, const struct engine_hid_service *s)
{
	bool usb = s->has_pnp && s->vendor_source == SOURCE_USB;

	if (s->map_len > sizeof(s->map))
		return (EINVAL);
	return (hid_attach_map(h, dev, device_id, name, name_len, s->index,
	    s->map, s->map_len, usb, s->vendor, s->product, s->version));
}

int
hid_attach_map(struct hid *h, uint32_t dev, const char *device_id,
    const uint8_t *name, size_t name_len, int index, const uint8_t *map,
    size_t map_len, bool usb, uint16_t vendor, uint16_t product,
    uint16_t version)
{
	static struct inst want;	/* 5 KB: not on the stack */
	struct inst *in;
	int error, i;

	if (map_len == 0 || map_len > sizeof(want.map))
		return (EINVAL);
	memset(&want, 0, sizeof(want));
	want.dev = dev;
	want.index = index;
	want.map_len = (uint16_t)map_len;
	memcpy(want.map, map, map_len);
	if (usb) {
		want.vendor = vendor;
		want.product = product;
		want.version = version;
	}

	/* The same device back from sleep: set its link up again (6). */
	if ((in = find(h, dev, index)) != NULL) {
		if (in->state == S_READY && in->map_len == want.map_len &&
		    memcmp(in->map, want.map, want.map_len) == 0 &&
		    in->vendor == want.vendor && in->product == want.product &&
		    in->version == want.version) {
			if ((error = set_link(in, true)) != 0)
				return (error);
			if (in->out_len > 0)
				h->send(h->arg, dev, in->index, in->out,
				    in->out_len);
			return (0);
		}
		log_msg(LOG_INFO, "bthid: %s changed; made again", device_id);
		inst_close(in);
	}

	for (i = 0; i < HID_INSTANCES_MAX && h->inst[i].used; i++)
		;
	if (i == HID_INSTANCES_MAX) {
		log_msg(LOG_WARNING, "bthid: too many input devices");
		return (ENOSPC);
	}
	in = &h->inst[i];
	*in = want;
	in->fd = -1;
	if ((error = create(h, in, device_id, name, name_len)) != 0) {
		inst_close(in);
		return (error);
	}
	in->used = true;
	release_setup(in, device_id);
	return (0);
}

void
hid_input(struct hid *h, uint32_t dev, int index, const uint8_t *report,
    size_t len)
{
	struct inst *in;

	if ((in = find(h, dev, index)) == NULL || len == 0)
		return;
	release_keep(in, report, len);
	if (write(in->fd, report, len) >= 0)
		return;
	if (errno == ENXIO) {
		log_msg(LOG_WARNING, "bthid: input device gone");
		inst_close(in);
	} else
		log_msg(LOG_WARNING, "bthid: write: %m");
}

void
hid_link_down(struct hid *h, uint32_t dev)
{
	int i;

	for (i = 0; i < HID_INSTANCES_MAX; i++) {
		if (!h->inst[i].used || h->inst[i].dev != dev)
			continue;
		/* Dropped before READY: drivers may be wrong; make again. */
		if (h->inst[i].state != S_READY) {
			inst_close(&h->inst[i]);
			continue;
		}
		if (h->inst[i].link)
			release_all(&h->inst[i]);
		if (set_link(&h->inst[i], false) != 0)
			inst_close(&h->inst[i]);
	}
}

void
hid_remove(struct hid *h, uint32_t dev)
{
	int i;

	for (i = 0; i < HID_INSTANCES_MAX; i++)
		if (h->inst[i].used && h->inst[i].dev == dev)
			inst_close(&h->inst[i]);
}

int
hid_count(const struct hid *h, uint32_t dev)
{
	int i, n;

	for (i = n = 0; i < HID_INSTANCES_MAX; i++)
		if (h->inst[i].used && h->inst[i].dev == dev)
			n++;
	return (n);
}

static void
answer_data(struct inst *in, uint32_t sequence, int error,
    const uint8_t *data, size_t len)
{
	struct bthid_answer a;

	memset(&a, 0, sizeof(a));
	a.sequence = sequence;
	a.error = (uint32_t)error;
	if (error == 0 && len > 0) {
		a.length = (uint32_t)len;
		a.data = (uint64_t)(uintptr_t)data;
	}
	if (IOCTL(in->fd, BTHID_ANSWER, &a) != 0 && errno != ESRCH)
		log_msg(LOG_WARNING, "bthid: answer: %m");
}

static void
answer(struct inst *in, uint32_t sequence, int error)
{

	answer_data(in, sequence, error, NULL, 0);
}

void
hid_set_ask(struct hid *h, hid_ask_fn *ask)
{

	h->ask = ask;
}

void
hid_answer(struct hid *h, uint32_t dev, int index, uint32_t sequence,
    int error, const uint8_t *data, size_t len)
{
	struct inst *in;

	if ((in = find(h, dev, index)) != NULL && in->fd >= 0)
		answer_data(in, sequence, error, data, len);
}

/* One record from the kernel (section 4, read); false to close. */
static bool
record(struct hid *h, struct inst *in, const uint8_t *buf, size_t len)
{
	struct bthid_record r;

	if (len < sizeof(r))
		return (true);
	memcpy(&r, buf, sizeof(r));
	if (r.length != len - sizeof(r))
		return (true);
	switch (r.operation) {
	case BTHID_OP_READY:
		if (r.value != 0) {
			log_msg(LOG_WARNING, "bthid: attaching failed: %s",
			    strerror((int)r.value));
			return (false);
		}
		in->state = S_READY;
		break;
	case BTHID_OP_OUTPUT:
		if (r.length == 0 || r.length > sizeof(in->out))
			break;
		memcpy(in->out, buf + sizeof(r), r.length);
		in->out_len = r.length;
		if (in->link)
			h->send(h->arg, in->dev, in->index, in->out,
			    in->out_len);
		break;
	case BTHID_OP_SET:
	case BTHID_OP_GET: {
		int error;

		if (r.sequence == 0)
			break;
		if (h->ask == NULL)
			error = EOPNOTSUPP;
		else if (!in->link)
			error = ENOTCONN;
		else
			error = h->ask(h->arg, in->dev, in->index, r.sequence,
			    r.operation == BTHID_OP_GET, r.report_type,
			    r.report_id, buf + sizeof(r), r.length);
		if (error != 0)
			answer(in, r.sequence, error);
		break;
	}
	default:	/* operations not known */
		if (r.sequence != 0)
			answer(in, r.sequence, EOPNOTSUPP);
		break;
	}
	return (true);
}

bool
hid_io(struct hid *h, int fd, bool eof)
{
	uint8_t buf[BTHID_MAX_RECORD];
	struct inst *in;
	ssize_t n;
	int i;

	for (i = 0; i < HID_INSTANCES_MAX; i++)
		if (h->inst[i].used && h->inst[i].fd == fd)
			break;
	if (i == HID_INSTANCES_MAX)
		return (false);
	in = &h->inst[i];
	for (;;) {
		if ((n = read(fd, buf, sizeof(buf))) < 0) {
			if (errno == EAGAIN || errno == EINTR)
				break;
			log_msg(LOG_WARNING, "bthid: read: %m");
			inst_close(in);
			return (true);
		}
		if (n == 0 || !record(h, in, buf, (size_t)n)) {
			inst_close(in);
			return (true);
		}
	}
	if (eof)
		inst_close(in);
	return (true);
}
