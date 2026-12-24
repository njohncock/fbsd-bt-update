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
 * One ATT bearer (Core v7.0, Vol 3, Part F): the transaction queue that
 * keeps one request outstanding at a time (Section 3.3.2), the 30 s
 * transaction timer (3.3.3), ATT_MTU and the Exchange MTU request from
 * the peer (3.4.2), notifications and indications, confirmed (3.4.7),
 * and errors for requests nobody serves.
 *
 * It does no I/O: PDUs come in through att_input() and go out through
 * the send callback.  Users queue transactions, each with three
 * functions: send the next request, take a response, report the result.
 * A transaction's functions may queue new ones.  A transaction may be
 * reported before the function that queued it returns.
 */

#ifndef _ATT_H_
#define _ATT_H_

#include <sys/queue.h>

#include <stddef.h>
#include <stdint.h>
#include <time.h>

#define	ATT_DEFAULT_MTU		23	/* LE default ATT_MTU, Part G 5.2.1 */
#define	ATT_MAX_VALUE		512	/* Part F 3.2.9 */
#define	ATT_MAX_PDU		517	/* 512-octet value + header */
#define	ATT_TIMEOUT		30	/* seconds, Part F 3.3.3 */
#define	ATT_MAX_QUEUED		32	/* transactions waiting, engine.md 7 */

/* ATT opcodes (Part F 3.4.8) */
#define	ATT_ERROR_RSP			0x01
#define	ATT_EXCHANGE_MTU_REQ		0x02
#define	ATT_EXCHANGE_MTU_RSP		0x03
#define	ATT_FIND_INFORMATION_REQ	0x04
#define	ATT_FIND_INFORMATION_RSP	0x05
#define	ATT_FIND_BY_TYPE_VALUE_REQ	0x06
#define	ATT_FIND_BY_TYPE_VALUE_RSP	0x07
#define	ATT_READ_BY_TYPE_REQ		0x08
#define	ATT_READ_BY_TYPE_RSP		0x09
#define	ATT_READ_REQ			0x0a
#define	ATT_READ_RSP			0x0b
#define	ATT_READ_BLOB_REQ		0x0c
#define	ATT_READ_BLOB_RSP		0x0d
#define	ATT_READ_MULTIPLE_RSP		0x0f
#define	ATT_READ_BY_GROUP_TYPE_REQ	0x10
#define	ATT_READ_BY_GROUP_TYPE_RSP	0x11
#define	ATT_WRITE_REQ			0x12
#define	ATT_WRITE_RSP			0x13
#define	ATT_PREPARE_WRITE_RSP		0x17
#define	ATT_EXECUTE_WRITE_RSP		0x19
#define	ATT_HANDLE_VALUE_NTF		0x1b
#define	ATT_HANDLE_VALUE_IND		0x1d
#define	ATT_HANDLE_VALUE_CFM		0x1e
#define	ATT_READ_MULTIPLE_VARIABLE_RSP	0x21
#define	ATT_MULTIPLE_HANDLE_VALUE_NTF	0x23
#define	ATT_WRITE_CMD			0x52
#define	ATT_COMMAND_FLAG		0x40

/* ATT error codes (Part F, Table 3.4) */
#define	ATT_ERR_INVALID_HANDLE		0x01
#define	ATT_ERR_INVALID_PDU		0x04
#define	ATT_ERR_REQUEST_NOT_SUPPORTED	0x06
#define	ATT_ERR_INVALID_OFFSET		0x07
#define	ATT_ERR_ATTRIBUTE_NOT_FOUND	0x0a
#define	ATT_ERR_ATTRIBUTE_NOT_LONG	0x0b
#define	ATT_ERR_UNSUPPORTED_GROUP_TYPE	0x10

/*
 * Results of a transaction: 0 for success, an ATT error code (1-255)
 * from the server, or one of these.
 */
#define	ATT_ERR_TIMEOUT		(-1)	/* no response in 30 s: bearer dead */
#define	ATT_ERR_PROTOCOL	(-2)	/* malformed or inconsistent response */
#define	ATT_ERR_CLOSED		(-3)	/* bearer dead (timeout, send error) */

/* What a response function returns to ask for its next request. */
#define	ATT_MORE			0x100

struct att_bearer;
struct att_trans;

struct att_ops {
	/* Send one ATT PDU.  Return 0, or -1 if the bearer is unusable. */
	int	(*send)(void *arg, const uint8_t *pdu, size_t len);
	/*
	 * A notification or indication (Part F 3.4.7.1-2).  Indications
	 * are confirmed after this returns.
	 */
	void	(*value)(void *arg, uint16_t handle, const uint8_t *value,
		    size_t len, int indication);
	/*
	 * A request from the peer other than Exchange MTU, at least one
	 * octet long.  It must be answered with att_send() or
	 * att_send_error().  NULL: every such request is refused.
	 */
	void	(*request)(void *arg, const uint8_t *pdu, size_t len);
};

/*
 * A transaction, kept inside the user's own structure.  start() sends
 * the next request with att_request() and returns 1, or returns 0 when
 * there is nothing (more) to send, which finishes it with success.
 * response() gets a response PDU matching the outstanding request, with
 * error 0, or an ATT error code from a well-formed Error Response, with
 * the PDU; it returns 0, an error, or ATT_MORE.  done() reports the
 * result, once; the transaction is no longer queued, and done() may free
 * it.
 */
struct att_trans {
	int	(*start)(struct att_bearer *b, struct att_trans *t);
	int	(*response)(struct att_bearer *b, struct att_trans *t,
		    int error, const uint8_t *pdu, size_t len);
	void	(*done)(struct att_bearer *b, struct att_trans *t,
		    int error);
	STAILQ_ENTRY(att_trans)	 next;
};

/* rx_mtu is the largest ATT PDU this side can receive. */
struct att_bearer *att_new(const struct att_ops *ops, void *arg,
		    uint16_t rx_mtu);
/*
 * Free the bearer; release() gets each transaction still queued, without
 * a result.  Must not be called from one of the bearer's callbacks.
 */
void		 att_free(struct att_bearer *b,
		    void (*release)(struct att_trans *t));
uint16_t	 att_mtu(const struct att_bearer *b);
uint16_t	 att_rx_mtu(const struct att_bearer *b);
void		 att_mtu_offered(struct att_bearer *b, uint16_t mtu);
int		 att_dead(const struct att_bearer *b);

/*
 * Queue a transaction: 0, or -1 with errno EPIPE if the bearer is dead or
 * EBUSY if ATT_MAX_QUEUED transactions are already queued.  A
 * transaction counts once, however many requests it sends.
 */
int		 att_queue(struct att_bearer *b, struct att_trans *t);
void		 att_request(struct att_bearer *b, const uint8_t *pdu,
		    size_t len);
int		 att_send(struct att_bearer *b, const uint8_t *pdu,
		    size_t len);
void		 att_send_error(struct att_bearer *b, uint8_t req,
		    uint16_t handle, uint8_t code);

/* Input, and the transaction timer (monotonic seconds, 0 = stopped) */
void		 att_input(struct att_bearer *b, const uint8_t *pdu,
		    size_t len);
time_t		 att_deadline(const struct att_bearer *b);
/* The clock of att_deadline(): CLOCK_MONOTONIC, in seconds. */
time_t		 att_now(void);
void		 att_timeout(struct att_bearer *b);

#ifdef ATT_TESTING
extern time_t	(*att_clock)(void);
#endif

#endif /* !_ATT_H_ */
