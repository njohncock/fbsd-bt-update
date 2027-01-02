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

#include "clock.h"
#include "hci.h"
#include "hci_codes.h"
#include "log.h"

static int
sys_ioctl(int fd, unsigned long req, void *data)
{
	return (ioctl(fd, req, data));
}

#ifdef HCI_TESTING
int (*hci_ioctl)(int, unsigned long, void *) = sys_ioctl;
int (*hci_setsockopt)(int, int, int, const void *, socklen_t) = setsockopt;
#define	IOCTL		hci_ioctl
#define	SETSOCKOPT	hci_setsockopt
#else
#define	IOCTL		sys_ioctl
#define	SETSOCKOPT	setsockopt
#endif
#define	NOW()		clock_ms()

/* Resolving list commands, Core Vol 4 Part E (K272) */
#define	OCF_ADD_TO_RESOLVING	0x0027	/* 7.8.38 */
#define	OCF_CLEAR_RESOLVING	0x0029	/* 7.8.40 */
#define	OCF_RESOLUTION_ENABLE	0x002d	/* 7.8.44 */
#define	OCF_PRIVACY_MODE	0x004e	/* 7.8.77 */
#define	PRIVACY_DEVICE		0x01	/* device privacy mode */

/* Fixed parameter lengths of the events read here */
#define	LEN_DISCON		4	/* 7.7.5 */
#define	LEN_ENC_CHANGE		4	/* 7.7.8, v1 */
#define	LEN_KEY_REFRESH		3	/* 7.7.39, v1 */
#define	LEN_STATUS		4	/* 7.7.15 */
#define	LEN_LE_CONN		19	/* 7.7.65.1, with the subevent code */
#define	LEN_LE_ENH_CONN		31	/* 7.7.65.10, v1, the same */
#define	LEEV_EXT_ADV		0x0d	/* 7.7.65.13 */
#define	EXT_ADV_FIXED		24	/* its fixed octets for each report */
#define	EXT_ADV_REPORTS_MAX	10
#define	EXT_ADV_DATA_MAX	229
#define	HANDLE_MAX		0x0eff

struct cmd {
	uint16_t	 opcode;
	uint8_t		 len;
	uint8_t		 params[HCI_PARAMS_MAX];
	hci_done_cb	*done;
	void		*arg;
};

struct rs_end {
	hci_reconnect_done_cb	*done;
	void			*arg;
	int			 error;
	size_t			 added;
};

enum rs_step {
	RS_IDLE,
	RS_RES_OFF, RS_RES_CLEAR, RS_RES_ADD, RS_RES_MODE, RS_RES_ON,
	RS_CLEAR, RS_ADD
};

struct hci {
	int			 fd;
	struct ng_btsocket_hci_raw_filter filter;
	bool			 listed;	/* hci_reconnect_set() used */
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
	hci_reconnect_done_cb	*rs_done;
	void			*rs_arg;
	bool			 have_next;
	struct hci_device	 next[HCI_RECONNECT_MAX];
	size_t			 nnext;
	hci_reconnect_done_cb	*next_done;
	void			*next_arg;

	/* The resolving list (task F5b, D150) */
	bool			 scanning;
	bool			 parked;	/* waiting for the scan to end */
	bool			 no_privacy;	/* refused: not tried again */
	bool			 res_clean;	/* off and empty, or taken so */
	bool			 res_undo;	/* a privacy mode refused */
	bool			 res_full;	/* logged once */
	size_t			 ri, nres;
	bool			 res_busy;	/* refused while busy (F5c) */
	bool			 again_due;	/* the list set again at again_at */
	uint64_t		 again_at;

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
	h->filter = f;
	h->ops = ops;
	h->arg = arg;
	/*
	 * Taken as off and empty until a device with an IRK needs it: what
	 * an earlier run may have left holds only such devices, each in
	 * device privacy mode, and is cleared before the list is written.
	 */
	h->res_clean = true;
	return (h);
}

int
hci_listen(struct hci *h, const uint8_t *codes, size_t n)
{
	struct ng_btsocket_hci_raw_filter f = h->filter;
	size_t i;

	for (i = 0; i < n; i++) {
		if (codes[i] == 0 || codes[i] > sizeof(f.event_mask) * 8)
			return (EINVAL);
		bit_set(f.event_mask, codes[i] - 1);
	}
	if (SETSOCKOPT(h->fd, SOL_HCI_RAW, SO_HCI_RAW_FILTER, &f,
	    sizeof(f)) != 0)
		return (errno);
	h->filter = f;
	return (0);
}

int
hci_fd(const struct hci *h)
{
	return (h->fd);
}

#ifdef HCI_TESTING
unsigned
hci_damaged(const struct hci *h)
{
	return (h->damaged);
}
#endif

/* --- Commands --- */

int
hci_cmd(struct hci *h, uint16_t opcode, const void *params, size_t len,
    hci_done_cb *done, void *arg)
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
	hci_done_cb *done = c->done;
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

/*
 * HCI_LE_Extended_Advertising_Report (7.7.65.13), after the subevent code:
 * Num_Reports, then each field for all reports in turn, as the legacy
 * report (K136): Event_Type[i] (2 octets), Address_Type[i], Address[i],
 * Primary_PHY[i], Secondary_PHY[i], Advertising_SID[i], TX_Power[i],
 * RSSI[i], Periodic_Advertising_Interval[i] (2), Direct_Address_Type[i],
 * Direct_Address[i], Data_Length[i], Data[i].  A report whose data is
 * not complete (Event_Type bits 5 and 6) is dropped, its reassembly left
 * to task F6c2b; one with no address (0xFF), or a reserved type, skipped.
 */
static void
ext_adv(struct hci *h, const uint8_t *p, size_t len)
{
	struct hci_ext_adv r;
	const uint8_t *et, *at, *ad, *rs, *dl, *dd;
	size_t n, i, want, data;
	uint16_t type;

	if (len < 1 || (n = p[0]) < 1 || n > EXT_ADV_REPORTS_MAX ||
	    len < (want = 1 + n * EXT_ADV_FIXED)) {
		h->damaged++;
		return;
	}
	et = p + 1;
	at = et + 2 * n;
	ad = at + n;
	rs = ad + HCI_ADDR_SIZE * n + 4 * n;	/* past PHYs, SID, TX_Power */
	dl = rs + n + 2 * n + n + HCI_ADDR_SIZE * n;	/* past the direct */
	dd = dl + n;
	for (i = 0, data = 0; i < n; i++) {
		if (dl[i] > EXT_ADV_DATA_MAX) {
			h->damaged++;
			return;
		}
		data += dl[i];
	}
	if (len != want + data) {
		h->damaged++;
		return;
	}
	if (h->ops->ext_adv == NULL)
		return;
	for (i = 0; i < n; dd += dl[i], i++) {
		type = le16dec(et + 2 * i);
		if ((type & 0x0060) != 0 || at[i] > 0x03)
			continue;
		memset(&r, 0, sizeof(r));
		r.event_type = type;
		/* 0x02 and 0x03: resolved, given as the identity (F5b) */
		r.addr_type = at[i] & 0x01;
		memcpy(r.addr, ad + HCI_ADDR_SIZE * i, HCI_ADDR_SIZE);
		r.rssi = (int8_t)rs[i];
		r.data = dl[i] > 0 ? dd : NULL;
		r.data_len = dl[i];
		h->ops->ext_adv(h->arg, &r);
	}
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
		if (h->ops->le_connected != NULL)
			h->ops->le_connected(h->arg, &c);
		break;
	case NG_HCI_LEEV_ENH_CONN_COMPL:
		/*
		 * v1: as LE Connection Complete, with Local_ and
		 * Peer_Resolvable_Private_Address after Peer_Address, not
		 * used.  Peer_Address_Type 0x02 and 0x03 are a resolved
		 * address given as the identity, public and random (static):
		 * taken as 0 and 1, as the kernel takes them.
		 */
		if (len != LEN_LE_ENH_CONN) {
			h->damaged++;
			return;
		}
		memset(&c, 0, sizeof(c));
		c.status = p[1];
		if (!get_handle(h, p + 2, &c.handle))
			return;
		c.role = p[4];
		if (c.status == 0 && (c.role > 1 || p[5] > 3)) {
			h->damaged++;
			return;
		}
		c.peer_type = p[5] & 0x01;
		memcpy(c.peer, p + 6, HCI_ADDR_SIZE);
		c.interval = le16dec(p + 24);
		c.latency = le16dec(p + 26);
		c.timeout = le16dec(p + 28);
		if (h->ops->le_connected != NULL)
			h->ops->le_connected(h->arg, &c);
		break;
	case NG_HCI_LEEV_ADVREP:
		if (h->ops->adv_report != NULL)
			h->ops->adv_report(h->arg, p + 1, len - 1);
		break;
	case LEEV_EXT_ADV:
		ext_adv(h, p + 1, len - 1);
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
		if (get_handle(h, p + 1, &handle) && h->ops->disconnected)
			h->ops->disconnected(h->arg, handle, p[0], p[3]);
		break;
	case NG_HCI_EVENT_ENCRYPTION_CHANGE:
		/* Status, Connection_Handle, Encryption_Enabled */
		if (len != LEN_ENC_CHANGE) {
			h->damaged++;
			break;
		}
		if (get_handle(h, p + 1, &handle) && h->ops->encryption)
			h->ops->encryption(h->arg, handle, p[0], p[3]);
		break;
	case NG_HCI_EVENT_ENC_KEY_REFRESH_COMPL:
		/* Status, Connection_Handle */
		if (len != LEN_KEY_REFRESH) {
			h->damaged++;
			break;
		}
		if (get_handle(h, p + 1, &handle) && h->ops->encryption)
			h->ops->encryption(h->arg, handle, p[0],
			    p[0] == 0 ? HCI_ENC_REFRESHED : HCI_ENC_OFF);
		break;
	case NG_HCI_EVENT_LE:
		le_event(h, p, len);
		break;
	default:
		if (h->ops->event != NULL)
			h->ops->event(h->arg, b[1], p, len);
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
rs_end_later(struct hci *h, hci_reconnect_done_cb *done, void *arg,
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
	h->parked = false;
	h->retry_due = false;
	/* Resolution refused while busy: the same list again later (F5c). */
	h->again_due = h->res_busy && !h->no_privacy && !h->have_next;
	if (h->again_due)
		h->again_at = NOW() + HCI_RES_AGAIN_MS;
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

int
hci_le_extended(struct hci *h, bool *known)
{
	struct ng_btsocket_hci_raw_node_le_extended x;

	*known = false;
	memset(&x, 0, sizeof(x));
	if (IOCTL(h->fd, SIOC_HCI_RAW_NODE_SET_LE_EXTENDED, &x) != 0 ||
	    IOCTL(h->fd, SIOC_HCI_RAW_NODE_GET_LE_EXTENDED, &x) != 0)
		return (errno == EINVAL || errno == ENOTTY ? 0 : errno);
	*known = true;
	return (0);
}

int
hci_le_extended_set(struct hci *h, bool on, bool *is_on)
{
	struct ng_btsocket_hci_raw_node_le_extended x;

	memset(&x, 0, sizeof(x));
	x.le_extended = on ? 1 : 0;
	if (IOCTL(h->fd, SIOC_HCI_RAW_NODE_SET_LE_EXTENDED, &x) != 0)
		return (errno);
	memset(&x, 0, sizeof(x));
	if (IOCTL(h->fd, SIOC_HCI_RAW_NODE_GET_LE_EXTENDED, &x) != 0)
		return (errno);
	*is_on = x.le_extended != 0;
	return (0);
}

static void	rs_cmd_done(void *, int, uint8_t, const uint8_t *, size_t);

/* A device the resolving list can take: an IRK, an identity address. */
static bool
resolvable(const struct hci_device *d)
{

	/* Random static: the two most significant bits 1 (Vol 6 B 1.3.2.1) */
	return (d->has_irk && (d->type == 0 ||
	    (d->addr[HCI_ADDR_SIZE - 1] & 0xc0) == 0xc0));
}

static int
le_cmd(struct hci *h, uint16_t ocf, const void *p, size_t len)
{

	return (hci_cmd(h, NG_HCI_OPCODE(NG_HCI_OGF_LE, ocf), p, len,
	    rs_cmd_done, h));
}

/*
 * Sends the step's command: the resolving list's (K272), then Clear
 * (7.8.15), or Add for want[i] (7.8.16).
 */
static void
rs_send(struct hci *h)
{
	ng_hci_le_add_device_to_white_list_cp cp;
	const struct hci_device *d = &h->want[h->ri];
	uint8_t p[1 + HCI_ADDR_SIZE + 2 * HCI_IRK_SIZE];
	int error;

	switch (h->step) {
	case RS_RES_OFF:
	case RS_RES_ON:
		p[0] = h->step == RS_RES_ON ? 1 : 0;
		error = le_cmd(h, OCF_RESOLUTION_ENABLE, p, 1);
		break;
	case RS_RES_CLEAR:
		error = le_cmd(h, OCF_CLEAR_RESOLVING, NULL, 0);
		break;
	case RS_RES_ADD:
		/* Peer identity, its IRK, and our IRK: none (10.7) */
		memset(p, 0, sizeof(p));
		p[0] = d->type;
		memcpy(p + 1, d->addr, HCI_ADDR_SIZE);
		memcpy(p + 1 + HCI_ADDR_SIZE, d->irk, HCI_IRK_SIZE);
		error = le_cmd(h, OCF_ADD_TO_RESOLVING, p, sizeof(p));
		explicit_bzero(p, sizeof(p));
		break;
	case RS_RES_MODE:
		p[0] = d->type;
		memcpy(p + 1, d->addr, HCI_ADDR_SIZE);
		p[1 + HCI_ADDR_SIZE] = PRIVACY_DEVICE;
		error = le_cmd(h, OCF_PRIVACY_MODE, p, 2 + HCI_ADDR_SIZE);
		break;
	case RS_CLEAR:
		error = hci_cmd(h, NG_HCI_OPCODE(NG_HCI_OGF_LE,
		    NG_HCI_OCF_LE_CLEAR_WHITE_LIST), NULL, 0, rs_cmd_done, h);
		break;
	default:
		memset(&cp, 0, sizeof(cp));
		cp.address_type = h->want[h->i].type;
		memcpy(&cp.address, h->want[h->i].addr, HCI_ADDR_SIZE);
		error = hci_cmd(h, NG_HCI_OPCODE(NG_HCI_OGF_LE,
		    NG_HCI_OCF_LE_ADD_DEVICE_TO_WHITE_LIST), &cp, sizeof(cp),
		    rs_cmd_done, h);
		break;
	}
	if (error != 0)
		rs_end(h, error);
}

/* Whether the resolving list needs writing at all. */
static bool
res_needed(const struct hci *h)
{
	size_t i;

	if (h->no_privacy)
		return (false);
	if (!h->res_clean)
		return (true);		/* unknown, or holding entries */
	for (i = 0; i < h->nwant; i++)
		if (resolvable(&h->want[i]))
			return (true);
	return (false);
}

/* The next step after the resolving list, from want[ri] on. */
static void
res_next(struct hci *h)
{

	while (h->ri < h->nwant && !resolvable(&h->want[h->ri]))
		h->ri++;
	if (h->ri < h->nwant)
		h->step = RS_RES_ADD;
	else if (h->nres > 0)
		h->step = RS_RES_ON;
	else {
		h->res_clean = true;
		h->res_busy = false;
		h->step = RS_CLEAR;
	}
	h->retries = 0;
	rs_send(h);
}

/*
 * Still Command Disallowed after the retries, with no scan of ours: the
 * adapter is initiating a connection asked for directly, which turning
 * auto-connect off does not cancel and which may last its whole timeout
 * (7.8.44; F5c).  The resolving list is left for this round, its state
 * unknown, the auto-connect list is set as usual, and the whole is set
 * again after HCI_RES_AGAIN_MS (rs_end()).
 */
static void
res_busy(struct hci *h)
{

	if (!h->res_busy)
		log_msg(LOG_INFO, "address resolution waits: the adapter is "
		    "busy connecting; trying again every %d s",
		    HCI_RES_AGAIN_MS / 1000);
	h->res_busy = true;
	h->res_clean = false;
	h->res_undo = false;
	h->step = RS_CLEAR;
	h->retries = 0;
	rs_send(h);
}

/* The resolving list's steps answered (status 0 or a refusal). */
static void
res_done(struct hci *h, uint8_t status)
{

	switch (h->step) {
	case RS_RES_OFF:
		if (status != 0) {
			log_msg(LOG_NOTICE, "the adapter does not resolve "
			    "private addresses (status %#x): devices "
			    "reconnect by their own address", status);
			h->no_privacy = true;
			h->step = RS_CLEAR;
			break;
		}
		h->step = RS_RES_CLEAR;
		break;
	case RS_RES_CLEAR:
		if (status != 0) {
			log_msg(LOG_WARNING, "the adapter refused to clear "
			    "its resolving list, status %#x", status);
			h->res_clean = false;
			h->no_privacy = true;
			h->step = RS_CLEAR;
			break;
		}
		if (h->res_undo) {
			h->res_undo = false;
			h->res_clean = true;
			h->step = RS_CLEAR;
			break;
		}
		h->ri = 0;
		h->nres = 0;
		res_next(h);
		return;
	case RS_RES_ADD:
		if (status == 0) {
			h->step = RS_RES_MODE;
			break;
		}
		if (status == ERR_MEMORY_FULL) {
			if (!h->res_full)
				log_msg(LOG_WARNING, "the resolving list is "
				    "full: other devices reconnect by their "
				    "own address");
			h->res_full = true;
			h->ri = h->nwant;
		} else {
			log_msg(LOG_WARNING, "the adapter refused a device "
			    "for its resolving list, status %#x", status);
			h->ri++;
		}
		res_next(h);
		return;
	case RS_RES_MODE:
		if (status != 0) {
			/*
			 * Left in network privacy mode, the device would not
			 * be accepted by its identity address (7.8.38): the
			 * list is cleared and resolution stays off.
			 */
			log_msg(LOG_WARNING, "the adapter refused device "
			    "privacy mode, status %#x: private addresses are "
			    "not resolved", status);
			h->no_privacy = true;
			h->res_undo = true;
			h->step = RS_RES_CLEAR;
			break;
		}
		h->nres++;
		h->ri++;
		res_next(h);
		return;
	case RS_RES_ON:
		if (status != 0)
			log_msg(LOG_WARNING, "address resolution not turned "
			    "on, status %#x", status);
		else {
			log_msg(LOG_INFO, "address resolution on for %zu "
			    "device%s", h->nres, h->nres == 1 ? "" : "s");
			h->res_busy = false;
		}
		h->res_clean = false;
		h->step = RS_CLEAR;
		break;
	default:
		return;
	}
	h->retries = 0;
	rs_send(h);
}

void
hci_scanning(struct hci *h, bool on)
{

	h->scanning = on;
	if (!on && h->parked) {
		h->parked = false;
		h->retries = 0;
		rs_send(h);
	}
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
	h->step = res_needed(h) ? RS_RES_OFF : RS_CLEAR;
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
	/* After a busy refusal it is not as it should be (F5c). */
	if (h->added == h->nwant && !h->res_busy) {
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
	/* The resolving list waits for a scan to end (7.8.38, 7.8.44). */
	if (status == ERR_DISALLOWED && h->scanning && h->step >= RS_RES_OFF &&
	    h->step <= RS_RES_ON) {
		h->parked = true;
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
	if (status == ERR_DISALLOWED && h->step >= RS_RES_OFF &&
	    h->step <= RS_RES_ON) {
		res_busy(h);
		return;
	}
	if (h->step >= RS_RES_OFF && h->step <= RS_RES_ON) {
		res_done(h, status);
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
    hci_reconnect_done_cb *done, void *arg)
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
		/* Waiting: nothing is outstanding, so end it now. */
		if (h->retry_due || h->parked)
			rs_end(h, ECANCELED);
		return (0);
	}
	h->listed = true;
	memcpy(h->want, sorted, sizeof(h->want));
	h->nwant = n;
	h->rs_done = done;
	h->rs_arg = arg;
	rs_start(h);
	return (0);
}

/* --- Timers --- */

static void
again_done(void *arg __unused, int error __unused, size_t added __unused)
{
}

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
	if (h->again_due && h->again_at < due)
		due = h->again_at;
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
	/* want[] still holds the list last set; nobody waits for it. */
	if (h->again_due && now >= h->again_at && h->step == RS_IDLE &&
	    !h->freeing) {
		h->again_due = false;
		h->rs_done = again_done;
		h->rs_arg = NULL;
		rs_start(h);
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
hci_ready(struct hci *h, bool *ready)
{
	struct ng_btsocket_hci_raw_node_state r;

	memset(&r, 0, sizeof(r));
	if (IOCTL(h->fd, SIOC_HCI_RAW_NODE_GET_STATE, &r) != 0)
		return (errno);
	*ready = (r.state & NG_HCI_UNIT_READY) == NG_HCI_UNIT_READY;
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
	if (h->listed)
		(void)autoconnect(h, 1, false, NULL);
	close(h->fd);
	free(h);
}
