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
 * A libFuzzer target for LE pairing, le_pairing.c (task H2d, D535).
 * Invented bytes alone would rarely get past the first Pairing Confirm,
 * so the engine pairs against the tests' simulated Peripheral,
 * ../smp_peer.c, which really does each method, and the input alters
 * what that Peripheral sends.  The engine's own PDUs reach the
 * Peripheral unchanged.  Random numbers and key pairs stay real
 * (D534): the same input takes the same path with other values.
 *
 * Input:
 *   octet 0	the Peripheral's IO capability, modulo 5
 *   octet 1	bit 0 Secure Connections; bit 1 the debug key pair;
 *		bit 2 the user refuses Just Works; bit 3 agrees inside the
 *		callback
 *   octet 2	its largest key size, 16 less this modulo 10
 *   octet 3	low four bits: the keys it distributes, XOR ENC|ID;
 *		high four: those it asks for
 *   octet 4	the controller's result for a right key, 0 success
 *   then, for each PDU the Peripheral sends, one action octet, modulo 8:
 *	0, 7	pass it on
 *	1	drop it
 *	2	cut it to (next octet) modulo its length, at least 1
 *	3	XOR the octet at (next octet) modulo its length with the
 *		octet after, if not zero
 *	4	replace it: a length octet, 1 to 65, and that many octets
 *	5	pass it on, then a PDU given as in 4
 *	6	drop it and let the 30 s timer run out
 *   Past the end of the input every PDU is passed on.
 *
 * The controller encrypts with success only when the key asked for is
 * the one the Peripheral expects and octet 4 is 0; otherwise with
 * octet 4, or 1.
 *
 * abort() (a finding) if: a PDU sent is empty or over
 * LE_PAIRING_MAX_PDU; once the engine has reported, it sends anything
 * but a 2-octet Pairing Failed (which answers a new Pairing Request);
 * paired() comes twice, or before encryption succeeded, or with a key
 * size other than 16; failed() comes after paired(); a run with nothing
 * altered, a key size of 16, encryption succeeding, the user agreeing
 * and no debug key pair ends without pairing (the engine refuses that
 * key, Section 2.3.5.6.1, le_pairing_test:sc_debug_key_refused), unless
 * the Peripheral asks for an LTK or IRK, which the engine never offers
 * and so refuses (Section 3.6.1); or the input leaves anything
 * allocated (as fuzz_gatt, K530).  OpenSSL's per-thread error queue,
 * which a public key off the curve writes to, is cleared first: it is
 * OpenSSL's own, a fixed number of entries reused, not a leak.
 */

#include <sys/param.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <openssl/err.h>

#include "clock.h"
#include "le_pairing.h"
#include "smp_peer.h"

int	LLVMFuzzerInitialize(int *, char ***);
int	LLVMFuzzerTestOneInput(const uint8_t *, size_t);

/* As fuzz_gatt.c (K530). */
int	__sanitizer_install_malloc_and_free_hooks(
	    void (*)(const volatile void *, size_t),
	    void (*)(const volatile void *));

/*
 * Only this thread's: libFuzzer's own threads allocate meanwhile, and
 * the hooks see every thread.
 */
static _Thread_local long live;
static _Thread_local bool counting;

static void
count_malloc(const volatile void *p __unused, size_t n __unused)
{

	if (counting)
		live++;
}

static void
count_free(const volatile void *p __unused)
{

	if (counting)
		live--;
}

#define	QLEN	64

struct pdu {
	uint8_t		b[LE_PAIRING_MAX_PDU];
	size_t		len;
};

struct queue {
	struct pdu	q[QLEN];
	int		head, tail;
};

static struct {
	const uint8_t		*in;
	size_t			 left;
	struct smp_peer_cfg	 cfg;
	struct queue		 to_periph, to_central;
	struct le_pairing_conn	*conn;
	bool			 refuse, inline_agree, want_agree;
	bool			 altered, timed_out;
	bool			 encrypt_req, encrypted;
	uint8_t			 enc_key[16];
	int			 paired, failed;
	uint8_t			 key_size;
} T;

static time_t now = 1000;

static const uint8_t IA[6] = { 0x11, 0x22, 0x33, 0x44, 0x55, 0x66 };
static const uint8_t RA[6] = { 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xc6 };

static time_t
f_clock(void)
{

	return (now);
}

static bool
take(uint8_t *v)
{

	if (T.left == 0)
		return (false);
	*v = *T.in++;
	T.left--;
	return (true);
}

static void
push(struct queue *q, const uint8_t *b, size_t len)
{

	if (len == 0 || len > LE_PAIRING_MAX_PDU || q->tail - q->head >= QLEN)
		return;
	memcpy(q->q[q->tail % QLEN].b, b, len);
	q->q[q->tail % QLEN].len = len;
	q->tail++;
}

static bool
pop(struct queue *q, struct pdu *p)
{

	if (q->head == q->tail)
		return (false);
	*p = q->q[q->head++ % QLEN];
	return (true);
}

/* A length octet, 1 to 65, then that many octets, while they last. */
static void
push_given(void)
{
	uint8_t b[LE_PAIRING_MAX_PDU], l;
	size_t n;

	if (!take(&l))
		return;
	l = (uint8_t)(1 + l % LE_PAIRING_MAX_PDU);
	for (n = 0; n < l && take(&b[n]); n++)
		;
	push(&T.to_central, b, n);
}

/* The Peripheral's PDUs, altered as the input says. */
static void
to_central(const uint8_t *b, size_t len)
{
	uint8_t p[LE_PAIRING_MAX_PDU], a, i, x;

	if (len == 0 || len > sizeof(p))
		abort();		/* smp_peer.c sends neither */
	memcpy(p, b, len);
	if (!take(&a))
		a = 0;
	switch (a % 8) {
	case 1:
		T.altered = true;
		return;
	case 2:
		if (take(&i) && len > 1) {
			len = 1 + i % (len - 1);
			T.altered = true;
		}
		break;
	case 3:
		if (take(&i) && take(&x) && x != 0) {
			p[i % len] ^= x;
			T.altered = true;
		}
		break;
	case 4:
		T.altered = true;
		push_given();
		return;
	case 5:
		push(&T.to_central, p, len);
		T.altered = true;
		push_given();
		return;
	case 6:
		T.altered = true;
		T.timed_out = true;
		return;
	default:
		break;
	}
	push(&T.to_central, p, len);
}

/* --- The engine's callbacks --- */

static int
f_send(void *arg __unused, const uint8_t *pdu, size_t len)
{

	if (len == 0 || len > LE_PAIRING_MAX_PDU)
		abort();
	if ((T.paired > 0 || T.failed > 0) &&
	    (len != 2 || pdu[0] != LE_PAIRING_PAIRING_FAILED))
		abort();
	push(&T.to_periph, pdu, len);
	return (0);
}

static int
f_encrypt(void *arg __unused, const uint8_t ltk[16], uint16_t ediv __unused,
    const uint8_t rand[8] __unused)
{

	memcpy(T.enc_key, ltk, 16);
	T.encrypt_req = true;
	return (0);
}

static void
f_passkey(void *arg __unused, uint32_t passkey)
{

	if (passkey > 999999)
		abort();
	smp_peer.shown_passkey = passkey;
}

static void
f_needs_agreement(void *arg __unused)
{

	if (T.refuse)
		(void)le_pairing_reject(T.conn,
		    LE_PAIRING_ERR_UNSPECIFIED_REASON);
	else if (T.inline_agree)
		(void)le_pairing_agree(T.conn);
	else
		T.want_agree = true;
}

static void
f_security_request(void *arg __unused, uint8_t auth __unused)
{
}

static void
f_paired(void *arg __unused, const struct le_pairing_keys *keys)
{

	if (T.paired > 0 || !T.encrypted || keys->key_size != 16)
		abort();
	T.paired++;
}

static void
f_failed(void *arg __unused, int how __unused, uint8_t reason __unused)
{

	if (T.paired > 0)
		abort();
	T.failed++;
}

static const struct le_pairing_ops ops = {
	.send = f_send,
	.encrypt = f_encrypt,
	.passkey = f_passkey,
	.needs_agreement = f_needs_agreement,
	.security_request = f_security_request,
	.paired = f_paired,
	.failed = f_failed,
};

/* Pass PDUs both ways and play the controller until nothing moves. */
static void
run(void)
{
	struct pdu p;
	uint8_t status;
	bool moved;

	do {
		moved = false;
		while (pop(&T.to_periph, &p)) {
			smp_peer_input(p.b, p.len);
			moved = true;
		}
		while (pop(&T.to_central, &p)) {
			le_pairing_input(T.conn, p.b, p.len);
			moved = true;
		}
		if (T.timed_out) {
			T.timed_out = false;
			if (le_pairing_deadline(T.conn) != 0) {
				now = le_pairing_deadline(T.conn);
				le_pairing_timeout(T.conn);
			}
			moved = true;
		}
		if (T.want_agree) {
			T.want_agree = false;
			(void)le_pairing_agree(T.conn);
			moved = true;
		}
		if (T.encrypt_req) {
			T.encrypt_req = false;
			moved = true;
			status = T.cfg.enc_status;
			if (memcmp(T.enc_key, smp_peer.expect_key, 16) != 0 &&
			    status == 0)
				status = 1;
			if (status == 0)
				T.encrypted = true;
			le_pairing_encrypted(T.conn, status);
			if (status == 0)
				smp_peer_distribute();
		}
	} while (moved);
}

/* One pairing; the input is already set in T. */
static void
pair(void)
{
	uint8_t v;

	T.cfg.io = take(&v) ? v % 5 : LE_PAIRING_IO_DISPLAY_ONLY;
	v = 0;
	(void)take(&v);
	T.cfg.sc = (v & 1) != 0;
	T.cfg.debug_pk = (v & 2) != 0;
	T.refuse = (v & 4) != 0;
	T.inline_agree = (v & 8) != 0;
	T.cfg.max_key = (uint8_t)(16 - (take(&v) ? v % 10 : 0));
	v = 0;
	(void)take(&v);
	T.cfg.rdist = (uint8_t)((v ^ (LE_PAIRING_DIST_ENC_KEY |
	    LE_PAIRING_DIST_ID_KEY)) & 0x0f);
	T.cfg.idist = (uint8_t)(v >> 4);
	T.cfg.enc_status = take(&v) ? v : 0;

	smp_peer_reset(&T.cfg, 0, IA, 1, RA, to_central);
	if ((T.conn = le_pairing_conn_new(&ops, NULL, 0, IA, 1, RA)) == NULL)
		abort();
	if (le_pairing_start(T.conn) == 0)
		run();
	if (!T.altered && T.cfg.max_key == 16 && T.cfg.enc_status == 0 &&
	    !T.refuse && !(T.cfg.sc && T.cfg.debug_pk) &&
	    (T.cfg.idist & (LE_PAIRING_DIST_ENC_KEY |
	    LE_PAIRING_DIST_ID_KEY)) == 0 && T.paired != 1)
		abort();
	le_pairing_conn_free(T.conn);
	smp_peer_free();
}

/*
 * OpenSSL keeps what it sets up at its first use: one pairing of each
 * kind first, before any input's allocations are counted.
 */
int
LLVMFuzzerInitialize(int *argc __unused, char ***argv __unused)
{
	static const uint8_t warm[2][2] = { { 0, 0 }, { 0, 1 } };
	int i;

	clock_s_fn = f_clock;
	for (i = 0; i < 2; i++) {
		memset(&T, 0, sizeof(T));
		T.in = warm[i];
		T.left = sizeof(warm[i]);
		pair();
	}
	if (__sanitizer_install_malloc_and_free_hooks(count_malloc,
	    count_free) == 0)
		abort();
	return (0);
}

int
LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{

	memset(&T, 0, sizeof(T));
	T.in = data;
	T.left = size;
	now = 1000;
	live = 0;
	counting = true;
	pair();
	ERR_clear_error();
	counting = false;
	if (live != 0)
		abort();
	return (0);
}
