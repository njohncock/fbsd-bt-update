/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The fbsd-ble authors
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
 * The ATT bearer of att.h.  Section numbers are those of Bluetooth Core
 * v7.0, Vol 3, Part F, unless another part is named.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/queue.h>
#include <errno.h>
#include <stdlib.h>
#include <time.h>

#include "att.h"

struct att_bearer {
	const struct att_ops	*ops;
	void			*arg;
	uint16_t		 rx_mtu;
	uint16_t		 mtu;		/* ATT_MTU */
	int			 dead;
	uint8_t			 pending;	/* request opcode, or 0 */
	int			 nqueued;
	time_t			 deadline;
	STAILQ_HEAD(, att_trans) queue;
};

static void	kick(struct att_bearer *b);

static time_t
real_now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (ts.tv_sec);
}

#ifdef ATT_TESTING
time_t	(*att_clock)(void) = real_now;
#define	mono_now()	att_clock()
#else
#define	mono_now()	real_now()
#endif

time_t
att_now(void)
{

	return (mono_now());
}

struct att_bearer *
att_new(const struct att_ops *ops, void *arg, uint16_t rx_mtu)
{
	struct att_bearer *b;

	if ((b = calloc(1, sizeof(*b))) == NULL)
		return (NULL);
	b->ops = ops;
	b->arg = arg;
	b->rx_mtu = MAX(MIN(rx_mtu, ATT_MAX_PDU), ATT_DEFAULT_MTU);
	b->mtu = ATT_DEFAULT_MTU;
	STAILQ_INIT(&b->queue);
	return (b);
}

void
att_free(struct att_bearer *b, void (*release)(struct att_trans *t))
{
	struct att_trans *t;

	if (b == NULL)
		return;
	while ((t = STAILQ_FIRST(&b->queue)) != NULL) {
		STAILQ_REMOVE_HEAD(&b->queue, next);
		b->nqueued--;
		release(t);
	}
	free(b);
}

uint16_t
att_mtu(const struct att_bearer *b)
{

	return (b->mtu);
}

uint16_t
att_rx_mtu(const struct att_bearer *b)
{

	return (b->rx_mtu);
}

/* The peer's Rx MTU, from either side's exchange (3.4.2.2). */
void
att_mtu_offered(struct att_bearer *b, uint16_t mtu)
{

	if (mtu >= ATT_DEFAULT_MTU)
		b->mtu = MIN(b->rx_mtu, mtu);
}

int
att_dead(const struct att_bearer *b)
{

	return (b->dead);
}

time_t
att_deadline(const struct att_bearer *b)
{

	return (b->pending != 0 ? b->deadline : 0);
}

/* Remove the first transaction and report its result. */
static void
finish(struct att_bearer *b, int error)
{
	struct att_trans *t;

	if ((t = STAILQ_FIRST(&b->queue)) == NULL)
		return;
	STAILQ_REMOVE_HEAD(&b->queue, next);
	b->nqueued--;
	t->done(b, t, error);
}

/* The bearer can no longer be used: fail every transaction. */
static void
kill_bearer(struct att_bearer *b, int error)
{

	b->dead = 1;
	b->pending = 0;
	while (!STAILQ_EMPTY(&b->queue))
		finish(b, error);
}

int
att_send(struct att_bearer *b, const uint8_t *pdu, size_t len)
{

	if (b->dead)
		return (-1);
	if (b->ops->send(b->arg, pdu, len) != 0) {
		kill_bearer(b, ATT_ERR_CLOSED);
		return (-1);
	}
	return (0);
}

void
att_request(struct att_bearer *b, const uint8_t *pdu, size_t len)
{

	b->pending = pdu[0];
	b->deadline = mono_now() + ATT_TIMEOUT;
	if (att_send(b, pdu, len) != 0)
		b->pending = 0;
}

void
att_send_error(struct att_bearer *b, uint8_t req, uint16_t handle,
    uint8_t code)
{
	uint8_t pdu[5];

	pdu[0] = ATT_ERROR_RSP;
	pdu[1] = req;
	le16enc(&pdu[2], handle);
	pdu[4] = code;
	att_send(b, pdu, sizeof(pdu));
}

/* Start the first queued transaction if no request is outstanding. */
static void
kick(struct att_bearer *b)
{
	struct att_trans *t;

	while (!b->dead && b->pending == 0 &&
	    (t = STAILQ_FIRST(&b->queue)) != NULL) {
		if (t->start(b, t))
			return;
		finish(b, 0);
	}
}

int
att_queue(struct att_bearer *b, struct att_trans *t)
{

	if (b->dead) {
		errno = EPIPE;
		return (-1);
	}
	if (b->nqueued >= ATT_MAX_QUEUED) {
		errno = EBUSY;
		return (-1);
	}
	STAILQ_INSERT_TAIL(&b->queue, t, next);
	b->nqueued++;
	kick(b);
	return (0);
}

void
att_timeout(struct att_bearer *b)
{

	/* 3.3.3: the transaction failed; no more PDUs on the bearer */
	if (b->pending != 0)
		kill_bearer(b, ATT_ERR_TIMEOUT);
}

/*
 * A response: check that it answers the outstanding request, then let the
 * first transaction go on with its next request or finish it.
 */
static void
got_response(struct att_bearer *b, const uint8_t *p, size_t n)
{
	struct att_trans *t = STAILQ_FIRST(&b->queue);
	int r;

	if (b->pending == 0 || t == NULL)
		return;			/* nothing asked: ignore */

	if (p[0] == ATT_ERROR_RSP) {
		if (n != 5 || p[1] != b->pending)
			r = ATT_ERR_PROTOCOL;
		else
			r = t->response(b, t, p[4], p, n);
	} else if (p[0] != b->pending + 1)
		r = ATT_ERR_PROTOCOL;
	else
		r = t->response(b, t, 0, p, n);

	b->pending = 0;
	if (r == ATT_MORE) {
		if (t->start(b, t))
			return;
		r = 0;
	}
	finish(b, r);
	kick(b);
}

/* The peer's Exchange MTU Request (3.4.2.1) */
static void
got_mtu_request(struct att_bearer *b, const uint8_t *p, size_t n)
{
	uint8_t rsp[3];

	if (n != 3) {
		att_send_error(b, p[0], 0, ATT_ERR_INVALID_PDU);
		return;
	}
	rsp[0] = ATT_EXCHANGE_MTU_RSP;
	le16enc(&rsp[1], b->rx_mtu);
	if (att_send(b, rsp, sizeof(rsp)) == 0)
		att_mtu_offered(b, le16dec(&p[1]));
}

static int
is_response(uint8_t opcode)
{

	switch (opcode) {
	case ATT_ERROR_RSP:
	case ATT_EXCHANGE_MTU_RSP:
	case ATT_FIND_INFORMATION_RSP:
	case ATT_FIND_BY_TYPE_VALUE_RSP:
	case ATT_READ_BY_TYPE_RSP:
	case ATT_READ_RSP:
	case ATT_READ_BLOB_RSP:
	case ATT_READ_MULTIPLE_RSP:
	case ATT_READ_BY_GROUP_TYPE_RSP:
	case ATT_WRITE_RSP:
	case ATT_PREPARE_WRITE_RSP:
	case ATT_EXECUTE_WRITE_RSP:
	case ATT_READ_MULTIPLE_VARIABLE_RSP:
		return (1);
	}
	return (0);
}

void
att_input(struct att_bearer *b, const uint8_t *p, size_t n)
{
	uint8_t cfm;

	if (n < 1 || n > ATT_MAX_PDU || b->dead)
		return;

	if (is_response(p[0])) {
		got_response(b, p, n);
		return;
	}
	switch (p[0]) {
	case ATT_HANDLE_VALUE_NTF:
		/* 3.4.7.1: an invalid handle is ignored */
		if (n >= 3 && le16dec(&p[1]) != 0)
			b->ops->value(b->arg, le16dec(&p[1]), &p[3], n - 3, 0);
		return;
	case ATT_HANDLE_VALUE_IND:
		/* 3.4.7.2: confirmed even when invalid */
		if (n >= 3 && le16dec(&p[1]) != 0)
			b->ops->value(b->arg, le16dec(&p[1]), &p[3], n - 3, 1);
		cfm = ATT_HANDLE_VALUE_CFM;
		att_send(b, &cfm, 1);
		return;
	case ATT_HANDLE_VALUE_CFM:
	case ATT_MULTIPLE_HANDLE_VALUE_NTF:
		return;		/* we send no indications, enabled no MHVN */
	case ATT_EXCHANGE_MTU_REQ:
		got_mtu_request(b, p, n);
		return;
	}
	if (p[0] & ATT_COMMAND_FLAG)
		return;		/* 3.3: unsupported commands ignored */
	if (b->ops->request != NULL)
		b->ops->request(b->arg, p, n);
	else
		att_send_error(b, p[0], 0, ATT_ERR_REQUEST_NOT_SUPPORTED);
}
