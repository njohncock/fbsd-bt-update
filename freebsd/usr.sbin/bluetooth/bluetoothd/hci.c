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
 * One adapter's control socket, as hci.h describes.  Section numbers are
 * those of Bluetooth Core v7.0, Vol 4, Part E, unless another part is
 * named.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/ioctl.h>
#include <sys/socket.h>

#define	L2CAP_SOCKET_CHECKED
#include <bitstring.h>
#include <bluetooth.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>

#include "hci.h"
#include "log.h"

static int
sys_ioctl(int fd, unsigned long req, void *data)
{
	return (ioctl(fd, req, data));
}

static uint64_t
mono_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ((uint64_t)ts.tv_sec * 1000 + (uint64_t)ts.tv_nsec / 1000000);
}

#ifdef HCI_TESTING
int (*hci_ioctl)(int, unsigned long, void *) = sys_ioctl;
int (*hci_setsockopt)(int, int, int, const void *, socklen_t) = setsockopt;
uint64_t (*hci_clock)(void) = mono_ms;
#define	IOCTL		hci_ioctl
#define	SETSOCKOPT	hci_setsockopt
#define	NOW()		hci_clock()
#else
#define	IOCTL		sys_ioctl
#define	SETSOCKOPT	setsockopt
#define	NOW()		mono_ms()
#endif

/* Controller error codes (Vol 1, Part F) */
#define	ERR_MEMORY_FULL		0x07	/* Memory Capacity Exceeded */
#define	ERR_DISALLOWED		0x0c	/* Command Disallowed */

/* Fixed parameter lengths of the events read here */
#define	LEN_DISCON		4	/* 7.7.5 */
#define	LEN_ENC_CHANGE		4	/* 7.7.8, v1 */
#define	LEN_KEY_REFRESH		3	/* 7.7.39, v1 */
#define	LEN_STATUS		4	/* 7.7.15 */
#define	LEN_LE_CONN		19	/* 7.7.65.1, with the subevent code */
#define	HANDLE_MAX		0x0eff

struct cmd {
	uint16_t	 opcode;
	uint8_t		 len;
	uint8_t		 params[HCI_PARAMS_MAX];
	hci_done_t	*done;
	void		*arg;
};

struct rs_end {
	hci_reconnect_done_t	*done;
	void			*arg;
	int			 error;
	size_t			 added;
};

enum rs_step { RS_IDLE, RS_CLEAR, RS_ADD };

struct hci {
	int			 fd;
	const struct hci_ops	*ops;
	void			*arg;
	unsigned		 damaged;
	bool			 freeing;

	/* Commands: q[head] is sent when sent is true. */
	struct cmd		 q[HCI_QUEUE_MAX];
	size_t			 head, n;
	bool			 sent;
	int			 send_error;
	uint64_t		 deadline;

	/* The auto-connect list being set, and the one after it. */
	enum rs_step		 step;
	struct hci_device	 want[HCI_RECONNECT_MAX];
	size_t			 nwant, i, added;
	int			 retries;
	bool			 retry_due;
	uint64_t		 retry_at;
	hci_reconnect_done_t	*rs_done;
	void			*rs_arg;
	bool			 have_next;
	struct hci_device	 next[HCI_RECONNECT_MAX];
	size_t			 nnext;
	hci_reconnect_done_t	*next_done;
	void			*next_arg;

	/* What the adapter was last given in full. */
	bool			 known;
	struct hci_device	 given[HCI_RECONNECT_MAX];
	size_t			 ngiven;

	/* Ends of hci_reconnect_set() waiting for hci_timer(). */
	struct rs_end		 ends[4];
	size_t			 nends;
};

static void	kick(struct hci *);
static void	rs_start(struct hci *);

struct hci *
hci_new(int fd, const struct hci_ops *ops, void *arg)
{
	struct ng_btsocket_hci_raw_filter f;
	struct hci *h;

	memset(&f, 0, sizeof(f));
	bit_set(f.packet_mask, NG_HCI_EVENT_PKT - 1);
	bit_set(f.event_mask, NG_HCI_EVENT_DISCON_COMPL - 1);
	bit_set(f.event_mask, NG_HCI_EVENT_ENCRYPTION_CHANGE - 1);
	bit_set(f.event_mask, NG_HCI_EVENT_COMMAND_COMPL - 1);
	bit_set(f.event_mask, NG_HCI_EVENT_COMMAND_STATUS - 1);
	bit_set(f.event_mask, NG_HCI_EVENT_ENC_KEY_REFRESH_COMPL - 1);
	bit_set(f.event_mask, NG_HCI_EVENT_LE - 1);
	if (SETSOCKOPT(fd, SOL_HCI_RAW, SO_HCI_RAW_FILTER, &f,
	    sizeof(f)) != 0)
		return (NULL);
	if ((h = calloc(1, sizeof(*h))) == NULL)
		return (NULL);
	h->fd = fd;
	h->ops = ops;
	h->arg = arg;
	return (h);
}

int
hci_fd(const struct hci *h)
{
	return (h->fd);
}

unsigned
hci_damaged(const struct hci *h)
{
	return (h->damaged);
}

/* --- Commands --- */

int
hci_cmd(struct hci *h, uint16_t opcode, const void *params, size_t len,
    hci_done_t *done, void *arg)
{
	struct cmd *c;

	if (opcode == 0 || len > HCI_PARAMS_MAX || (len > 0 &&
	    params == NULL) || done == NULL || h->freeing)
		return (EINVAL);
	if (h->n == HCI_QUEUE_MAX)
		return (ENOBUFS);
	c = &h->q[(h->head + h->n) % HCI_QUEUE_MAX];
	c->opcode = opcode;
	c->len = (uint8_t)len;
	if (len > 0)
		memcpy(c->params, params, len);
	c->done = done;
	c->arg = arg;
	h->n++;
	kick(h);
	return (0);
}

/*
 * Sends q[head] if nothing is outstanding: an HCI Command packet (5.4.1)
 * with FreeBSD's packet type in front.  A failed send is reported by the
 * next hci_timer(), never from inside hci_cmd().
 */
static void
kick(struct hci *h)
{
	uint8_t buf[sizeof(ng_hci_cmd_pkt_t) + HCI_PARAMS_MAX];
	ng_hci_cmd_pkt_t *p = (ng_hci_cmd_pkt_t *)buf;
	struct cmd *c;
	ssize_t r;

	if (h->sent || h->n == 0)
		return;
	c = &h->q[h->head];
	p->type = NG_HCI_CMD_PKT;
	p->opcode = htole16(c->opcode);
	p->length = c->len;
	memcpy(p + 1, c->params, c->len);
	do {
		r = send(h->fd, buf, sizeof(*p) + c->len, MSG_NOSIGNAL);
	} while (r < 0 && errno == EINTR);
	h->sent = true;
	h->send_error = r < 0 ? errno : 0;
	h->deadline = NOW() + (r < 0 ? 0 : HCI_CMD_TIMEOUT_MS);
	explicit_bzero(buf, sizeof(buf));	/* may hold a key */
}

static void
finish(struct hci *h, int error, uint8_t status, const uint8_t *ret,
    size_t len)
{
	struct cmd *c = &h->q[h->head];
	hci_done_t *done = c->done;
	void *arg = c->arg;

	explicit_bzero(c->params, sizeof(c->params));
	h->head = (h->head + 1) % HCI_QUEUE_MAX;
	h->n--;
	h->sent = false;
	done(arg, error, status, ret, len);
	kick(h);
}

/* --- Events --- */

static void
command_complete(struct hci *h, const uint8_t *p, size_t len)
{
	/* Num_HCI_Command_Packets, Command_Opcode, Return_Parameters */
	if (len < 3) {
		h->damaged++;
		return;
	}
	if (!h->sent || h->send_error != 0 ||
	    le16dec(p + 1) != h->q[h->head].opcode)
		return;		/* the kernel's own, or opcode 0 */
	if (len == 3)
		finish(h, EBADMSG, 0, NULL, 0);
	else
		finish(h, 0, p[3], p + 3, len - 3);
}

static void
command_status(struct hci *h, const uint8_t *p, size_t len)
{
	/* Status, Num_HCI_Command_Packets, Command_Opcode */
	if (len != LEN_STATUS) {
		h->damaged++;
		return;
	}
	if (!h->sent || h->send_error != 0 ||
	    le16dec(p + 2) != h->q[h->head].opcode)
		return;
	finish(h, 0, p[0], NULL, 0);
}

/* A Connection_Handle: 12 bits meaningful, up to 0x0EFF. */
static bool
get_handle(struct hci *h, const uint8_t *p, uint16_t *handle)
{
	*handle = le16dec(p) & 0x0fff;
	if (*handle > HANDLE_MAX) {
		h->damaged++;
		return (false);
	}
	return (true);
}

static void
le_event(struct hci *h, const uint8_t *p, size_t len)
{
	struct hci_le_conn c;

	if (len < 1) {
		h->damaged++;
		return;
	}
	switch (p[0]) {
	case NG_HCI_LEEV_CON_COMPL:
		/*
		 * Subevent_Code, Status, Connection_Handle, Role,
		 * Peer_Address_Type, Peer_Address, Connection_Interval,
		 * Peripheral_Latency, Supervision_Timeout,
		 * Central_Clock_Accuracy.
		 */
		if (len != LEN_LE_CONN) {
			h->damaged++;
			return;
		}
		memset(&c, 0, sizeof(c));
		c.status = p[1];
		if (!get_handle(h, p + 2, &c.handle))
			return;
		c.role = p[4];
		c.peer_type = p[5];
		memcpy(c.peer, p + 6, HCI_ADDR_SIZE);
		c.interval = le16dec(p + 12);
		c.latency = le16dec(p + 14);
		c.timeout = le16dec(p + 16);
		if (c.status == 0 && (c.role > 1 || c.peer_type > 1)) {
			h->damaged++;
			return;
		}
		h->ops->le_connected(h->arg, &c);
		break;
	case NG_HCI_LEEV_ADVREP:
		h->ops->adv_report(h->arg, p + 1, len - 1);
		break;
	default:
		break;		/* not asked for: ignored (5.4.4) */
	}
}

/*
 * One packet from the socket: FreeBSD's packet type, then an HCI Event
 * packet (5.4.4): Event_Code, Parameter_Total_Length, parameters.
 */
static void
packet(struct hci *h, const uint8_t *b, size_t n)
{
	const uint8_t *p = b + 3;
	size_t len;
	uint16_t handle;

	if (n < 3 || b[0] != NG_HCI_EVENT_PKT || b[2] != n - 3) {
		h->damaged++;
		return;
	}
	len = b[2];
	switch (b[1]) {
	case NG_HCI_EVENT_COMMAND_COMPL:
		command_complete(h, p, len);
		break;
	case NG_HCI_EVENT_COMMAND_STATUS:
		command_status(h, p, len);
		break;
	case NG_HCI_EVENT_DISCON_COMPL:
		/* Status, Connection_Handle, Reason */
		if (len != LEN_DISCON) {
			h->damaged++;
			break;
		}
		if (get_handle(h, p + 1, &handle))
			h->ops->disconnected(h->arg, handle, p[0], p[3]);
		break;
	case NG_HCI_EVENT_ENCRYPTION_CHANGE:
		/* Status, Connection_Handle, Encryption_Enabled */
		if (len != LEN_ENC_CHANGE) {
			h->damaged++;
			break;
		}
		if (get_handle(h, p + 1, &handle))
			h->ops->encryption(h->arg, handle, p[0], p[3] != 0);
		break;
	case NG_HCI_EVENT_ENC_KEY_REFRESH_COMPL:
		/* Status, Connection_Handle */
		if (len != LEN_KEY_REFRESH) {
			h->damaged++;
			break;
		}
		if (get_handle(h, p + 1, &handle))
			h->ops->encryption(h->arg, handle, p[0], p[0] == 0);
		break;
	case NG_HCI_EVENT_LE:
		le_event(h, p, len);
		break;
	default:
		break;
	}
}

void
hci_input(struct hci *h)
{
	/* Larger than any packet, so that a longer one shows. */
	uint8_t buf[3 + 255 + 64];
	ssize_t r;

	for (;;) {
		r = recv(h->fd, buf, sizeof(buf), MSG_DONTWAIT);
		if (r < 0) {
			if (errno == EINTR)
				continue;
			break;		/* EAGAIN, or the adapter is gone */
		}
		packet(h, buf, (size_t)r);
		if (h->freeing)
			break;
	}
}

/* --- The auto-connect list (K111; fbsd-ble's hcsecd/le_accept.c) --- */

static void
rs_end_later(struct hci *h, hci_reconnect_done_t *done, void *arg,
    int error, size_t added)
{
	struct rs_end *e;

	if (h->nends == nitems(h->ends))
		return;		/* cannot happen: at most two are open */
	e = &h->ends[h->nends++];
	e->done = done;
	e->arg = arg;
	e->error = error;
	e->added = added;
}

static int
dev_cmp(const void *a, const void *b)
{
	return (memcmp(a, b, sizeof(struct hci_device)));
}

/* Ends the list being set, and starts the next one if there is one. */
static void
rs_end(struct hci *h, int error)
{
	rs_end_later(h, h->rs_done, h->rs_arg, error, h->added);
	h->step = RS_IDLE;
	h->retry_due = false;
	if (h->have_next) {
		h->have_next = false;
		memcpy(h->want, h->next, sizeof(h->want));
		h->nwant = h->nnext;
		h->rs_done = h->next_done;
		h->rs_arg = h->next_arg;
		rs_start(h);
	}
}

/*
 * The kernel's setting.  SET is not answered; a GET after it returns once
 * the node has done it (fbsd-ble, le_accept.c).
 */
static int
autoconnect(struct hci *h, int set, bool on, bool *is_on)
{
	struct ng_btsocket_hci_raw_node_le_autoconnect a;

	memset(&a, 0, sizeof(a));
	a.le_autoconnect = on ? 1 : 0;
	if (set && IOCTL(h->fd, SIOC_HCI_RAW_NODE_SET_LE_AUTOCONNECT,
	    &a) != 0)
		return (errno);
	if (IOCTL(h->fd, SIOC_HCI_RAW_NODE_GET_LE_AUTOCONNECT, &a) != 0)
		return (errno);
	if (is_on != NULL)
		*is_on = a.le_autoconnect != 0;
	return (0);
}

static void	rs_cmd_done(void *, int, uint8_t, const uint8_t *, size_t);

/* Sends the step's command: Clear (7.8.15), or Add for want[i] (7.8.16). */
static void
rs_send(struct hci *h)
{
	ng_hci_le_add_device_to_white_list_cp cp;
	int error;

	if (h->step == RS_CLEAR)
		error = hci_cmd(h, NG_HCI_OPCODE(NG_HCI_OGF_LE,
		    NG_HCI_OCF_LE_CLEAR_WHITE_LIST), NULL, 0, rs_cmd_done, h);
	else {
		memset(&cp, 0, sizeof(cp));
		cp.address_type = h->want[h->i].type;
		memcpy(&cp.address, h->want[h->i].addr, HCI_ADDR_SIZE);
		error = hci_cmd(h, NG_HCI_OPCODE(NG_HCI_OGF_LE,
		    NG_HCI_OCF_LE_ADD_DEVICE_TO_WHITE_LIST), &cp, sizeof(cp),
		    rs_cmd_done, h);
	}
	if (error != 0)
		rs_end(h, error);
}

static void
rs_start(struct hci *h)
{
	bool on;
	int error;

	h->added = 0;
	if ((error = autoconnect(h, 0, false, &on)) != 0) {
		if (error == EINVAL || error == ENOTTY ||
		    error == EOPNOTSUPP)
			error = ENOTSUP;
		rs_end(h, error);
		return;
	}
	if (h->known && h->ngiven == h->nwant && memcmp(h->given, h->want,
	    h->nwant * sizeof(h->want[0])) == 0 && on == (h->nwant > 0)) {
		h->added = h->nwant;
		rs_end(h, 0);		/* as it should be */
		return;
	}
	/* The list cannot change while the node initiates on it (7.8.16). */
	h->known = false;
	if ((error = autoconnect(h, 1, false, NULL)) != 0) {
		rs_end(h, error);
		return;
	}
	h->step = RS_CLEAR;
	h->retries = 0;
	rs_send(h);
}

/* Adds want[i], or switches auto-connect on once all are added. */
static void
rs_add_next(struct hci *h)
{
	int error;

	if (h->i < h->nwant) {
		h->retries = 0;
		rs_send(h);
		return;
	}
	if (h->added > 0 && (error = autoconnect(h, 1, true, NULL)) != 0) {
		rs_end(h, error);
		return;
	}
	if (h->added == h->nwant) {
		h->known = true;
		memcpy(h->given, h->want, sizeof(h->given));
		h->ngiven = h->nwant;
	}
	rs_end(h, 0);
}

static void
rs_cmd_done(void *arg, int error, uint8_t status, const uint8_t *ret __unused,
    size_t len __unused)
{
	struct hci *h = arg;

	if (h->freeing)
		return;
	if (h->have_next) {		/* replaced: the next one starts */
		rs_end(h, ECANCELED);
		return;
	}
	if (error != 0) {		/* no answer: auto-connect stays off */
		rs_end(h, error);
		return;
	}
	/*
	 * Command Disallowed while the cancelled background connection
	 * winds down (7.8.13): again shortly.
	 */
	if (status == ERR_DISALLOWED && h->retries < HCI_RETRIES) {
		h->retries++;
		h->retry_due = true;
		h->retry_at = NOW() + HCI_RETRY_MS;
		return;
	}
	if (h->step == RS_CLEAR) {
		if (status != 0) {
			rs_end(h, EIO);
			return;
		}
		h->step = RS_ADD;
		h->i = 0;
		rs_add_next(h);
		return;
	}
	if (status == 0)
		h->added++;
	else
		log_msg(LOG_WARNING, "the adapter refused an auto-connect " \
		    "device, status %#x", status);
	if (status == ERR_MEMORY_FULL)
		h->i = h->nwant;	/* the list is full */
	else
		h->i++;
	rs_add_next(h);
}

int
hci_reconnect_set(struct hci *h, const struct hci_device *devs, size_t n,
    hci_reconnect_done_t *done, void *arg)
{
	struct hci_device sorted[HCI_RECONNECT_MAX];
	size_t i;

	if (n > HCI_RECONNECT_MAX || (n > 0 && devs == NULL) ||
	    done == NULL || h->freeing)
		return (EINVAL);
	memset(sorted, 0, sizeof(sorted));
	for (i = 0; i < n; i++) {
		if (devs[i].type > 1)
			return (EINVAL);
		sorted[i] = devs[i];
	}
	qsort(sorted, n, sizeof(sorted[0]), dev_cmp);
	if (h->step != RS_IDLE) {
		if (h->have_next)
			rs_end_later(h, h->next_done, h->next_arg,
			    ECANCELED, 0);
		h->have_next = true;
		memcpy(h->next, sorted, sizeof(h->next));
		h->nnext = n;
		h->next_done = done;
		h->next_arg = arg;
		/* Waiting to retry: nothing is outstanding, so end it now. */
		if (h->retry_due)
			rs_end(h, ECANCELED);
		return (0);
	}
	memcpy(h->want, sorted, sizeof(h->want));
	h->nwant = n;
	h->rs_done = done;
	h->rs_arg = arg;
	rs_start(h);
	return (0);
}

/* --- Timers --- */

int
hci_timeout(const struct hci *h)
{
	uint64_t now = NOW(), due = UINT64_MAX;

	if (h->nends > 0)
		return (0);
	if (h->sent)
		due = h->deadline;
	if (h->retry_due && h->retry_at < due)
		due = h->retry_at;
	if (due == UINT64_MAX)
		return (-1);
	return (due <= now ? 0 : (int)(due - now));
}

void
hci_timer(struct hci *h)
{
	struct rs_end e;
	uint64_t now = NOW();

	if (h->sent && now >= h->deadline)
		finish(h, h->send_error != 0 ? h->send_error : ETIMEDOUT, 0,
		    NULL, 0);
	if (h->retry_due && now >= h->retry_at) {
		h->retry_due = false;
		rs_send(h);
	}
	while (h->nends > 0) {
		e = h->ends[0];
		memmove(h->ends, h->ends + 1, --h->nends * sizeof(e));
		e.done(e.arg, e.error, e.added);
	}
}

/* --- What the kernel knows --- */

int
hci_bdaddr(struct hci *h, uint8_t addr[HCI_ADDR_SIZE])
{
	struct ng_btsocket_hci_raw_node_bdaddr r;

	memset(&r, 0, sizeof(r));
	if (IOCTL(h->fd, SIOC_HCI_RAW_NODE_GET_BDADDR, &r) != 0)
		return (errno);
	memcpy(addr, &r.bdaddr, HCI_ADDR_SIZE);
	return (0);
}

int
hci_links(struct hci *h, struct hci_link *links, size_t max, size_t *n)
{
	struct ng_btsocket_hci_raw_con_list r;
	ng_hci_node_con_ep c[HCI_LINKS_MAX];
	uint32_t i;

	*n = 0;
	memset(c, 0, sizeof(c));
	r.num_connections = HCI_LINKS_MAX;
	r.connections = c;
	if (IOCTL(h->fd, SIOC_HCI_RAW_NODE_GET_CON_LIST, &r) != 0)
		return (errno);
	for (i = 0; i < r.num_connections && i < HCI_LINKS_MAX &&
	    *n < max; i++) {
		if ((c[i].link_type != NG_HCI_LINK_LE_PUBLIC &&
		    c[i].link_type != NG_HCI_LINK_LE_RANDOM) ||
		    c[i].state != NG_HCI_CON_OPEN ||
		    c[i].con_handle > HANDLE_MAX)
			continue;
		links[*n].handle = c[i].con_handle;
		links[*n].role = c[i].role;
		links[*n].peer_type =
		    c[i].link_type == NG_HCI_LINK_LE_RANDOM ? 1 : 0;
		memcpy(links[*n].peer, &c[i].bdaddr, HCI_ADDR_SIZE);
		links[*n].encrypted =
		    c[i].encryption_mode != NG_HCI_ENCRYPTION_MODE_NONE;
		(*n)++;
	}
	return (0);
}

/* --- The end --- */

void
hci_free(struct hci *h)
{
	struct cmd *c;
	size_t i;

	if (h == NULL)
		return;
	h->freeing = true;
	while (h->n > 0) {
		c = &h->q[h->head];
		h->head = (h->head + 1) % HCI_QUEUE_MAX;
		h->n--;
		c->done(c->arg, ECANCELED, 0, NULL, 0);
		explicit_bzero(c->params, sizeof(c->params));
	}
	if (h->step != RS_IDLE)
		rs_end_later(h, h->rs_done, h->rs_arg, ECANCELED, h->added);
	if (h->have_next)
		rs_end_later(h, h->next_done, h->next_arg, ECANCELED, 0);
	for (i = 0; i < h->nends; i++)
		h->ends[i].done(h->ends[i].arg, h->ends[i].error,
		    h->ends[i].added);
	/*
	 * Leave the adapter as the base stack expects it, with auto-connect
	 * off (task E4a); a crash leaves it on, and the next start turns it
	 * off first (roadmap 3.10).  An error, as when the adapter is gone,
	 * changes nothing.
	 */
	(void)autoconnect(h, 1, false, NULL);
	close(h->fd);
	free(h);
}
