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
 * The Security Manager Protocol, Central side.  See le_pairing.h.  Section
 * numbers are those of Bluetooth Core v7.0, Vol 3, Part H.
 */

#include <sys/param.h>
#include <sys/endian.h>

#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "le_pairing.h"

enum le_pairing_state {
	LE_PAIRING_IDLE,		/* no pairing yet */
	LE_PAIRING_W4_RESPONSE,		/* sent Pairing Request */
	LE_PAIRING_W4_AGREEMENT,	/* Just Works: waiting for a yes */
	LE_PAIRING_LP_W4_CONFIRM,	/* legacy: sent our confirm */
	LE_PAIRING_LP_W4_RANDOM,	/* legacy: sent our random */
	LE_PAIRING_SC_W4_PUBLIC_KEY,	/* SC: sent our public key */
	LE_PAIRING_SC_W4_CONFIRM,	/* SC: waiting for Cb or Cbi */
	LE_PAIRING_SC_W4_RANDOM,	/* SC: sent Na or Nai */
	LE_PAIRING_SC_W4_DHKEY_CHECK,	/* SC: sent Ea */
	LE_PAIRING_W4_ENCRYPTION,	/* asked the controller to encrypt */
	LE_PAIRING_W4_KEYS,		/* key distribution (Section 3.6.1) */
	LE_PAIRING_DONE,		/* paired */
	LE_PAIRING_FAILED,		/* failed; see timed_out */
};

struct le_pairing_conn {
	const struct le_pairing_ops	*ops;
	void				*arg;
	enum le_pairing_state		 state;
	int				 timed_out;
	time_t				 deadline;	/* 0: timer stopped */

	uint8_t				 iat, rat;
	uint8_t				 ia[LE_CRYPTO_ADDR_SIZE];
	uint8_t				 ra[LE_CRYPTO_ADDR_SIZE];
	uint8_t				 preq[LE_CRYPTO_PAIRING_CMD_SIZE];
	uint8_t				 pres[LE_CRYPTO_PAIRING_CMD_SIZE];

	int				 sc;		/* Secure Connections */
	int				 passkey_entry;	/* else Just Works */
	uint32_t			 passkey;
	uint8_t				 key_size;
	/* passkey, or 0 */
	uint8_t				 r[LE_CRYPTO_KEY_SIZE];

	/* LE legacy pairing (Section 2.3.5.5) */
	uint8_t				 tk[LE_CRYPTO_KEY_SIZE];
	uint8_t				 mrand[LE_CRYPTO_KEY_SIZE];
	uint8_t				 mconfirm[LE_CRYPTO_KEY_SIZE];

	/* LE Secure Connections (Section 2.3.5.6) */
	struct le_crypto_p256		*p256;
	uint8_t				 pkax[LE_CRYPTO_P256_SIZE];
	uint8_t				 pkbx[LE_CRYPTO_P256_SIZE];
	uint8_t				 dhkey[LE_CRYPTO_P256_SIZE];
	uint8_t				 na[LE_CRYPTO_KEY_SIZE];
	uint8_t				 nb[LE_CRYPTO_KEY_SIZE];
	/* passkey round, 0 to 19 */
	int				 round;

	/* Cb, Cbi */
	uint8_t				 sconfirm[LE_CRYPTO_KEY_SIZE];
	uint8_t				 mackey[LE_CRYPTO_KEY_SIZE];

	uint8_t				 dist;		/* keys still to come */
	uint8_t				 expect;	/* next key command */
	struct le_pairing_keys		 keys;

	/*
	 * Keys that arrived before the encryption change was reported:
	 * the SMP channel and the HCI events are read separately.
	 */
	int				 npending;
	uint8_t				 pending[4][1 + LE_CRYPTO_KEY_SIZE];
	size_t				 pendlen[4];
};

/* The fields of our Pairing Request (Section 3.5.1) */
static const uint8_t le_pairing_preq[LE_CRYPTO_PAIRING_CMD_SIZE] = {
	LE_PAIRING_PAIRING_REQUEST,
	LE_PAIRING_IO_DISPLAY_ONLY,
	0x00,				/* no OOB data */
	LE_PAIRING_AUTH_BONDING | LE_PAIRING_AUTH_MITM | LE_PAIRING_AUTH_SC |
	    LE_PAIRING_AUTH_CT2,
	16,				/* maximum key size */
	0x00,				/* initiator distributes nothing */
	LE_PAIRING_DIST_ENC_KEY | LE_PAIRING_DIST_ID_KEY,
};

/*
 * The debug public key (Section 2.3.5.6.1), least significant octet
 * first.  A peer using it lets anyone listening derive the LTK.
 */
static const uint8_t le_pairing_debug_pkx[LE_CRYPTO_P256_SIZE] = {
	0xe6, 0x9d, 0x35, 0x0e, 0x48, 0x01, 0x03, 0xcc,
	0xdb, 0xfd, 0xf4, 0xac, 0x11, 0x91, 0xf4, 0xef,
	0xb9, 0xa5, 0xf9, 0xe9, 0xa7, 0x83, 0x2c, 0x5e,
	0x2c, 0xbe, 0x97, 0xf2, 0xd2, 0x03, 0xb0, 0x20
};

static time_t
real_now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (ts.tv_sec);
}

#ifdef LE_PAIRING_TESTING
time_t	(*le_pairing_clock)(void) = real_now;
#define	now()	le_pairing_clock()
#else
#define	now()	real_now()
#endif

time_t
le_pairing_now(void)
{

	return (now());
}

/* Start or restart the Security Manager Timer (Section 3.4). */
static void
timer_reset(struct le_pairing_conn *c)
{

	c->deadline = now() + LE_PAIRING_TIMEOUT;
}

/* Forget everything secret about the pairing in progress. */
static void
wipe(struct le_pairing_conn *c)
{

	le_crypto_p256_free(c->p256);
	c->p256 = NULL;
	explicit_bzero(c->tk, sizeof(c->tk));
	explicit_bzero(c->mrand, sizeof(c->mrand));
	explicit_bzero(c->dhkey, sizeof(c->dhkey));
	explicit_bzero(c->na, sizeof(c->na));
	explicit_bzero(c->nb, sizeof(c->nb));
	explicit_bzero(c->r, sizeof(c->r));
	explicit_bzero(c->mackey, sizeof(c->mackey));
	explicit_bzero(&c->keys, sizeof(c->keys));
	explicit_bzero(c->pending, sizeof(c->pending));
	c->npending = 0;
	c->passkey = 0;
}

static void
end(struct le_pairing_conn *c, enum le_pairing_state state)
{

	c->state = state;
	c->deadline = 0;
	wipe(c);
}

/* Send a PDU; the timer restarts whenever one is queued (Section 3.4). */
static int
send_pdu(struct le_pairing_conn *c, const uint8_t *pdu, size_t len)
{

	if (c->ops->send(c->arg, pdu, len) != 0) {
		end(c, LE_PAIRING_FAILED);
		c->ops->failed(c->arg, LE_PAIRING_FAIL_SEND, 0);
		return (-1);
	}
	if (c->deadline != 0)
		timer_reset(c);

	return (0);
}

static int
send_value(struct le_pairing_conn *c, uint8_t code, const uint8_t *v,
    size_t len)
{
	uint8_t pdu[LE_PAIRING_MAX_PDU];

	pdu[0] = code;
	memcpy(&pdu[1], v, len);

	return (send_pdu(c, pdu, 1 + len));
}

/* Abort with Pairing Failed (Section 3.5.5). */
static void
fail(struct le_pairing_conn *c, uint8_t reason)
{
	uint8_t pdu[2] = { LE_PAIRING_PAIRING_FAILED, reason };

	c->ops->send(c->arg, pdu, sizeof(pdu));
	end(c, LE_PAIRING_FAILED);
	c->ops->failed(c->arg, LE_PAIRING_FAIL_LOCAL, reason);
}

static void
random_bytes(uint8_t *p, size_t n)
{

	arc4random_buf(p, n);
}

/* Mask a key to the agreed size (Section 2.3.4). */
static void
mask_key(uint8_t key[LE_CRYPTO_KEY_SIZE], uint8_t size)
{

	memset(&key[size], 0, LE_CRYPTO_KEY_SIZE - size);
}

/* A 6-digit passkey as a 128-bit integer (Sections 2.3.5.3, 2.2.8). */
static void
passkey_value(uint8_t v[LE_CRYPTO_KEY_SIZE], uint32_t passkey)
{

	memset(v, 0, LE_CRYPTO_KEY_SIZE);
	le32enc(v, passkey);
}

struct le_pairing_conn *
le_pairing_conn_new(const struct le_pairing_ops *ops, void *arg, uint8_t iat,
    const uint8_t ia[LE_CRYPTO_ADDR_SIZE], uint8_t rat,
    const uint8_t ra[LE_CRYPTO_ADDR_SIZE])
{
	struct le_pairing_conn *c;

	if ((c = calloc(1, sizeof(*c))) == NULL)
		return (NULL);
	c->ops = ops;
	c->arg = arg;
	c->state = LE_PAIRING_IDLE;
	c->iat = iat & 1;
	c->rat = rat & 1;
	memcpy(c->ia, ia, LE_CRYPTO_ADDR_SIZE);
	memcpy(c->ra, ra, LE_CRYPTO_ADDR_SIZE);

	return (c);
}

void
le_pairing_conn_free(struct le_pairing_conn *c)
{

	if (c == NULL)
		return;
	wipe(c);
	explicit_bzero(c, sizeof(*c));
	free(c);
}

/* Is a pairing in progress? */
int
le_pairing_busy(const struct le_pairing_conn *c)
{

	return (c->state != LE_PAIRING_IDLE && c->state != LE_PAIRING_DONE &&
	    c->state != LE_PAIRING_FAILED);
}

time_t
le_pairing_deadline(const struct le_pairing_conn *c)
{

	return (c->deadline);
}

/*
 * The timer expired: the procedure has failed, and no further SMP
 * command may be sent on this link (Section 3.4).
 */
void
le_pairing_timeout(struct le_pairing_conn *c)
{

	if (c->deadline == 0)
		return;
	end(c, LE_PAIRING_FAILED);
	c->timed_out = 1;
	c->ops->failed(c->arg, LE_PAIRING_FAIL_TIMEOUT, 0);
}

/* Start pairing: the Pairing Feature Exchange (Section 3.5.1). */
int
le_pairing_start(struct le_pairing_conn *c)
{

	if (le_pairing_busy(c) || c->timed_out)
		return (-1);
	wipe(c);
	memcpy(c->preq, le_pairing_preq, sizeof(c->preq));
	c->state = LE_PAIRING_W4_RESPONSE;
	timer_reset(c);

	return (send_pdu(c, c->preq, sizeof(c->preq)));
}

/*
 * Refuse pairing: while waiting for agreement, end it with this reason
 * (reported as a local failure); when idle, answer a Security Request
 * (Section 2.4.6).
 */
int
le_pairing_reject(struct le_pairing_conn *c, uint8_t reason)
{
	uint8_t pdu[2] = { LE_PAIRING_PAIRING_FAILED, reason };

	if (c->state == LE_PAIRING_W4_AGREEMENT) {
		fail(c, reason);
		return (0);
	}
	if (le_pairing_busy(c) || c->timed_out)
		return (-1);

	return (c->ops->send(c->arg, pdu, sizeof(pdu)));
}

/* LE legacy pairing phase 2: send our confirm (Section 2.3.5.5). */
static void
legacy_start(struct le_pairing_conn *c)
{

	memset(c->tk, 0, sizeof(c->tk));		/* Just Works */
	if (c->passkey_entry)
		memcpy(c->tk, c->r, sizeof(c->tk));	/* Section 2.3.5.3 */
	random_bytes(c->mrand, sizeof(c->mrand));
	if (le_crypto_c1(c->tk, c->mrand, c->preq, c->pres, c->iat, c->ia,
	    c->rat, c->ra, c->mconfirm) != 0) {
		fail(c, LE_PAIRING_ERR_UNSPECIFIED_REASON);
		return;
	}
	c->state = LE_PAIRING_LP_W4_CONFIRM;
	send_value(c, LE_PAIRING_PAIRING_CONFIRM, c->mconfirm,
	    LE_CRYPTO_KEY_SIZE);
}

/* LE Secure Connections: send our public key (Section 2.3.5.6.1). */
static void
sc_start(struct le_pairing_conn *c)
{
	uint8_t pdu[1 + 2 * LE_CRYPTO_P256_SIZE];

	/* A new key pair for every pairing (Section 2.3.6). */
	if ((c->p256 = le_crypto_p256_generate()) == NULL ||
	    le_crypto_p256_public(c->p256, &pdu[1],
	    &pdu[1 + LE_CRYPTO_P256_SIZE]) != 0) {
		fail(c, LE_PAIRING_ERR_UNSPECIFIED_REASON);
		return;
	}
	memcpy(c->pkax, &pdu[1], LE_CRYPTO_P256_SIZE);
	pdu[0] = LE_PAIRING_PAIRING_PUBLIC_KEY;
	c->state = LE_PAIRING_SC_W4_PUBLIC_KEY;
	send_pdu(c, pdu, sizeof(pdu));
}

/*
 * Authentication stage 1 (Sections 2.3.5.6.2 and 2.3.5.6.3).  Just Works:
 * the responder commits first, so we only pick Na and wait.  Passkey
 * Entry: in round i we commit to bit i of the passkey, least significant
 * first, and send Cai.
 */
static void
sc_stage1_round(struct le_pairing_conn *c)
{
	uint8_t cai[LE_CRYPTO_KEY_SIZE], z;

	random_bytes(c->na, sizeof(c->na));
	c->state = LE_PAIRING_SC_W4_CONFIRM;
	if (!c->passkey_entry)
		return;

	z = 0x80 | ((c->passkey >> c->round) & 1);
	if (le_crypto_f4(c->pkax, c->pkbx, c->na, z, cai) != 0) {
		fail(c, LE_PAIRING_ERR_UNSPECIFIED_REASON);
		return;
	}
	send_value(c, LE_PAIRING_PAIRING_CONFIRM, cai, sizeof(cai));
}

/* Authentication stage 2 (Section 2.3.5.6.5): f5, then send Ea. */
static void
sc_stage2(struct le_pairing_conn *c)
{
	uint8_t ea[LE_CRYPTO_KEY_SIZE];

	if (le_crypto_f5(c->dhkey, c->na, c->nb, c->iat, c->ia, c->rat, c->ra,
	    c->mackey, c->keys.ltk) != 0 ||
	    le_crypto_f6(c->mackey, c->na, c->nb, c->r, &c->preq[1], c->iat,
	    c->ia, c->rat, c->ra, ea) != 0) {
		fail(c, LE_PAIRING_ERR_UNSPECIFIED_REASON);
		return;
	}
	c->state = LE_PAIRING_SC_W4_DHKEY_CHECK;
	send_value(c, LE_PAIRING_PAIRING_DHKEY_CHECK, ea, sizeof(ea));
}

/* Encrypt the link with the STK or LTK (Sections 2.4.4.1, 3.5.4). */
static void
start_encryption(struct le_pairing_conn *c,
    const uint8_t key[LE_CRYPTO_KEY_SIZE])
{
	static const uint8_t zero[8];

	c->state = LE_PAIRING_W4_ENCRYPTION;
	if (c->ops->encrypt(c->arg, key, 0, zero) != 0) {
		end(c, LE_PAIRING_FAILED);
		c->ops->failed(c->arg, LE_PAIRING_FAIL_ENCRYPTION, 0);
	}
}

static void
finish(struct le_pairing_conn *c)
{
	struct le_pairing_keys keys;

	keys = c->keys;
	end(c, LE_PAIRING_DONE);
	c->ops->paired(c->arg, &keys);
	explicit_bzero(&keys, sizeof(keys));
}

/*
 * The next key the Peripheral distributes, in the order of Section
 * 3.6.1, or 0 when it has sent them all.  We distribute none.
 */
static uint8_t
next_key(struct le_pairing_conn *c)
{

	switch (c->expect) {
	case 0:
		if (c->dist & LE_PAIRING_DIST_ENC_KEY)
			return (LE_PAIRING_ENCRYPTION_INFORMATION);
		/* FALLTHROUGH */
	case LE_PAIRING_CENTRAL_IDENTIFICATION:
		if (c->dist & LE_PAIRING_DIST_ID_KEY)
			return (LE_PAIRING_IDENTITY_INFORMATION);
		return (0);
	case LE_PAIRING_ENCRYPTION_INFORMATION:
		return (LE_PAIRING_CENTRAL_IDENTIFICATION);
	case LE_PAIRING_IDENTITY_INFORMATION:
		return (LE_PAIRING_IDENTITY_ADDRESS_INFORMATION);
	default:
		return (0);
	}
}

/* Secure Connections only if both support it (Section 3.5.1). */
static void
method_start(struct le_pairing_conn *c)
{

	if (c->sc)
		sc_start(c);
	else
		legacy_start(c);
}

/* The user agreed to pairing without a code: go on. */
int
le_pairing_agree(struct le_pairing_conn *c)
{

	if (c->state != LE_PAIRING_W4_AGREEMENT)
		return (-1);
	method_start(c);
	return (0);
}

/* Pairing Response (Section 3.5.2): check it and choose the method. */
static void
got_response(struct le_pairing_conn *c, const uint8_t *pdu)
{
	uint8_t io, oob, auth, max, idist, rdist;

	io = pdu[1];
	oob = pdu[2];
	auth = pdu[3];
	max = pdu[4];
	idist = pdu[5];
	rdist = pdu[6];

	if (io > LE_PAIRING_IO_KEYBOARD_DISPLAY || oob > 1 || max < 7 ||
	    max > 16) {
		fail(c, LE_PAIRING_ERR_INVALID_PARAMETERS);
		return;
	}
	/* The Peripheral may not add keys we did not ask for (3.6.1). */
	if ((idist & ~c->preq[5] &
	    (LE_PAIRING_DIST_ENC_KEY | LE_PAIRING_DIST_ID_KEY)) ||
	    (rdist & ~c->preq[6] &
	    (LE_PAIRING_DIST_ENC_KEY | LE_PAIRING_DIST_ID_KEY))) {
		fail(c, LE_PAIRING_ERR_INVALID_PARAMETERS);
		return;
	}
	c->key_size = max < c->preq[4] ? max : c->preq[4];	/* 2.3.4 */
	if (c->key_size < LE_PAIRING_MIN_KEY_SIZE) {
		fail(c, LE_PAIRING_ERR_ENCRYPTION_KEY_SIZE);
		return;
	}
	memcpy(c->pres, pdu, LE_CRYPTO_PAIRING_CMD_SIZE);
	c->sc = (auth & LE_PAIRING_AUTH_SC) != 0;

	/*
	 * Tables 2.6 and 2.7.  We have no OOB data.  In Secure Connections
	 * the Peripheral having ours would select OOB, which we cannot do.
	 * Otherwise our MITM flag makes the IO capabilities decide, and
	 * Table 2.8 for a DisplayOnly initiator gives Passkey Entry (we
	 * display) for a keyboard and Just Works for everything else.
	 */
	if (c->sc && oob) {
		fail(c, LE_PAIRING_ERR_OOB_NOT_AVAILABLE);
		return;
	}
	c->passkey_entry = io == LE_PAIRING_IO_KEYBOARD_ONLY ||
	    io == LE_PAIRING_IO_KEYBOARD_DISPLAY;
	memset(c->r, 0, sizeof(c->r));
	if (c->passkey_entry) {
		/* Random, new for each pairing (Section 2.3.5.3) */
		c->passkey = arc4random_uniform(1000000);
		passkey_value(c->r, c->passkey);
		c->ops->passkey(c->arg, c->passkey);
	}

	c->dist = rdist & (LE_PAIRING_DIST_ENC_KEY | LE_PAIRING_DIST_ID_KEY);
	if (c->sc)			/* EncKey is ignored in SC (3.6.1) */
		c->dist &= ~LE_PAIRING_DIST_ENC_KEY;

	/*
	 * Just Works protects against nothing that claims to be this
	 * device, so it goes on only once the user has agreed (roadmap
	 * 3.11, rule 4).  The state is set first, because the daemon may
	 * answer from inside the callback.
	 */
	if (!c->passkey_entry) {
		c->state = LE_PAIRING_W4_AGREEMENT;
		c->ops->needs_agreement(c->arg);
		return;
	}
	method_start(c);
}

/* The Peripheral's public key (Section 2.3.5.6.1). */
static void
got_public_key(struct le_pairing_conn *c, const uint8_t *pdu)
{
	const uint8_t *x, *y;

	x = &pdu[1];
	y = &pdu[1 + LE_CRYPTO_P256_SIZE];
	if (memcmp(x, le_pairing_debug_pkx, LE_CRYPTO_P256_SIZE) == 0) {
		fail(c, LE_PAIRING_ERR_INVALID_PARAMETERS);
		return;
	}
	/* Same X as ours, or not on the curve: DHKey Check Failed. */
	if (memcmp(x, c->pkax, LE_CRYPTO_P256_SIZE) == 0 ||
	    le_crypto_p256_dhkey(c->p256, x, y, c->dhkey) != 0) {
		fail(c, LE_PAIRING_ERR_DHKEY_CHECK_FAILED);
		return;
	}
	memcpy(c->pkbx, x, LE_CRYPTO_P256_SIZE);
	le_crypto_p256_free(c->p256);
	c->p256 = NULL;
	c->round = 0;
	sc_stage1_round(c);
}

static void
got_confirm(struct le_pairing_conn *c, const uint8_t *pdu)
{

	memcpy(c->sconfirm, &pdu[1], LE_CRYPTO_KEY_SIZE);
	if (c->state == LE_PAIRING_LP_W4_CONFIRM) {
		c->state = LE_PAIRING_LP_W4_RANDOM;
		send_value(c, LE_PAIRING_PAIRING_RANDOM, c->mrand,
		    LE_CRYPTO_KEY_SIZE);
	} else {
		c->state = LE_PAIRING_SC_W4_RANDOM;
		send_value(c, LE_PAIRING_PAIRING_RANDOM, c->na,
		    LE_CRYPTO_KEY_SIZE);
	}
}

/* Legacy: check the Peripheral's confirm, make the STK (2.3.5.5). */
static void
legacy_got_random(struct le_pairing_conn *c, const uint8_t *pdu)
{
	uint8_t srand[LE_CRYPTO_KEY_SIZE], confirm[LE_CRYPTO_KEY_SIZE];
	uint8_t stk[LE_CRYPTO_KEY_SIZE];

	memcpy(srand, &pdu[1], LE_CRYPTO_KEY_SIZE);
	if (le_crypto_c1(c->tk, srand, c->preq, c->pres, c->iat, c->ia, c->rat,
	    c->ra, confirm) != 0 ||
	    le_crypto_s1(c->tk, srand, c->mrand, stk) != 0) {
		fail(c, LE_PAIRING_ERR_UNSPECIFIED_REASON);
		return;
	}
	if (timingsafe_bcmp(confirm, c->sconfirm, LE_CRYPTO_KEY_SIZE) != 0 ||
	    memcmp(c->sconfirm, c->mconfirm, LE_CRYPTO_KEY_SIZE) == 0) {
		explicit_bzero(stk, sizeof(stk));
		fail(c, LE_PAIRING_ERR_CONFIRM_VALUE_FAILED);
		return;
	}
	mask_key(stk, c->key_size);
	start_encryption(c, stk);
	explicit_bzero(stk, sizeof(stk));
}

/* SC: check Cb or Cbi (Figures 2.3 and 2.4, steps 6a and 8a). */
static void
sc_got_random(struct le_pairing_conn *c, const uint8_t *pdu)
{
	uint8_t confirm[LE_CRYPTO_KEY_SIZE], z;

	memcpy(c->nb, &pdu[1], LE_CRYPTO_KEY_SIZE);
	z = c->passkey_entry ? 0x80 | ((c->passkey >> c->round) & 1) : 0;
	if (le_crypto_f4(c->pkbx, c->pkax, c->nb, z, confirm) != 0) {
		fail(c, LE_PAIRING_ERR_UNSPECIFIED_REASON);
		return;
	}
	if (timingsafe_bcmp(confirm, c->sconfirm, LE_CRYPTO_KEY_SIZE) != 0) {
		fail(c, LE_PAIRING_ERR_CONFIRM_VALUE_FAILED);
		return;
	}
	if (c->passkey_entry && ++c->round < 20) {
		sc_stage1_round(c);
		return;
	}
	sc_stage2(c);			/* Na = Na20, Nb = Nb20 */
}

/* SC: check Eb, then encrypt with the LTK (Section 2.3.5.6.5). */
static void
got_dhkey_check(struct le_pairing_conn *c, const uint8_t *pdu)
{
	uint8_t eb[LE_CRYPTO_KEY_SIZE];

	if (le_crypto_f6(c->mackey, c->nb, c->na, c->r, &c->pres[1], c->rat,
	    c->ra, c->iat, c->ia, eb) != 0) {
		fail(c, LE_PAIRING_ERR_UNSPECIFIED_REASON);
		return;
	}
	if (timingsafe_bcmp(eb, &pdu[1], LE_CRYPTO_KEY_SIZE) != 0) {
		fail(c, LE_PAIRING_ERR_DHKEY_CHECK_FAILED);
		return;
	}
	mask_key(c->keys.ltk, c->key_size);
	c->keys.have_ltk = 1;
	start_encryption(c, c->keys.ltk);
}

/* Key distribution (Sections 3.6.2 to 3.6.5). */
static void
got_key(struct le_pairing_conn *c, const uint8_t *pdu)
{
	static const uint8_t zero[LE_CRYPTO_KEY_SIZE];

	switch (pdu[0]) {
	case LE_PAIRING_ENCRYPTION_INFORMATION:
		memcpy(c->keys.ltk, &pdu[1], LE_CRYPTO_KEY_SIZE);
		mask_key(c->keys.ltk, c->key_size);
		break;
	case LE_PAIRING_CENTRAL_IDENTIFICATION:
		c->keys.ediv = le16dec(&pdu[1]);
		memcpy(c->keys.rand, &pdu[3], sizeof(c->keys.rand));
		c->keys.have_ltk = 1;
		break;
	case LE_PAIRING_IDENTITY_INFORMATION:
		/* All zeros: no resolvable private address (3.6.4). */
		memcpy(c->keys.irk, &pdu[1], LE_CRYPTO_KEY_SIZE);
		c->keys.have_irk = memcmp(c->keys.irk, zero,
		    LE_CRYPTO_KEY_SIZE) != 0;
		break;
	case LE_PAIRING_IDENTITY_ADDRESS_INFORMATION:
		if (pdu[1] > 1) {
			fail(c, LE_PAIRING_ERR_INVALID_PARAMETERS);
			return;
		}
		c->keys.id_addr_type = pdu[1];
		memcpy(c->keys.id_addr, &pdu[2], LE_CRYPTO_ADDR_SIZE);
		c->keys.have_id_addr = 1;
		break;
	}
	c->expect = pdu[0];
	if ((c->expect = next_key(c)) == 0)
		finish(c);
}

/* Feed in the key PDUs that arrived early. */
static void
replay(struct le_pairing_conn *c)
{
	uint8_t pdu[1 + LE_CRYPTO_KEY_SIZE];
	size_t len;
	int i, n;

	n = c->npending;
	c->npending = 0;
	for (i = 0; i < n && c->state == LE_PAIRING_W4_KEYS; i++) {
		len = c->pendlen[i];
		memcpy(pdu, c->pending[i], len);
		le_pairing_input(c, pdu, len);
	}
	explicit_bzero(pdu, sizeof(pdu));
	explicit_bzero(c->pending, sizeof(c->pending));
}

/* The encryption the engine asked for finished; status 0 is success. */
void
le_pairing_encrypted(struct le_pairing_conn *c, uint8_t status)
{

	if (c->state != LE_PAIRING_W4_ENCRYPTION)
		return;
	if (status != 0) {
		end(c, LE_PAIRING_FAILED);
		c->ops->failed(c->arg, LE_PAIRING_FAIL_ENCRYPTION, status);
		return;
	}
	c->keys.key_size = c->key_size;
	c->keys.sc = c->sc;
	/* Table 2.8: only Secure Connections Passkey Entry is MITM. */
	c->keys.authenticated = c->sc && c->passkey_entry;

	c->expect = 0;
	if ((c->expect = next_key(c)) == 0) {
		finish(c);
		return;
	}
	c->state = LE_PAIRING_W4_KEYS;
	replay(c);
}

/* Expected length of each command (Section 3.5 and 3.6), or 0. */
static size_t
pdu_length(uint8_t code)
{

	switch (code) {
	case LE_PAIRING_PAIRING_REQUEST:
	case LE_PAIRING_PAIRING_RESPONSE:
		return (LE_CRYPTO_PAIRING_CMD_SIZE);
	case LE_PAIRING_PAIRING_CONFIRM:
	case LE_PAIRING_PAIRING_RANDOM:
	case LE_PAIRING_ENCRYPTION_INFORMATION:
	case LE_PAIRING_IDENTITY_INFORMATION:
	case LE_PAIRING_PAIRING_DHKEY_CHECK:
		return (1 + LE_CRYPTO_KEY_SIZE);
	case LE_PAIRING_PAIRING_FAILED:
	case LE_PAIRING_SECURITY_REQUEST:
	case LE_PAIRING_PAIRING_KEYPRESS:
		return (2);
	case LE_PAIRING_CENTRAL_IDENTIFICATION:
		return (1 + 2 + 8);
	case LE_PAIRING_IDENTITY_ADDRESS_INFORMATION:
		return (1 + 1 + LE_CRYPTO_ADDR_SIZE);
	case LE_PAIRING_PAIRING_PUBLIC_KEY:
		return (1 + 2 * LE_CRYPTO_P256_SIZE);
	default:
		return (0);
	}
}

/* A PDU arrived on the SMP channel. */
void
le_pairing_input(struct le_pairing_conn *c, const uint8_t *pdu, size_t len)
{
	size_t want;
	uint8_t reason;

	if (len < 1 || c->timed_out)
		return;
	if ((want = pdu_length(pdu[0])) == 0)
		return;			/* reserved code: ignore (3.3) */
	if (len != want) {
		if (le_pairing_busy(c))
			fail(c, LE_PAIRING_ERR_INVALID_PARAMETERS);
		return;
	}

	switch (pdu[0]) {
	case LE_PAIRING_PAIRING_FAILED:
		if (le_pairing_busy(c)) {
			/* Reserved reasons count as Unspecified (Table 3.7). */
			reason = pdu[1];
			if (reason == 0 || reason > LE_PAIRING_ERR_BUSY)
				reason = LE_PAIRING_ERR_UNSPECIFIED_REASON;
			end(c, LE_PAIRING_FAILED);
			c->ops->failed(c->arg, LE_PAIRING_FAIL_REMOTE, reason);
		}
		return;
	case LE_PAIRING_SECURITY_REQUEST:
		/* Ignored while pairing (Section 2.4.6). */
		if (!le_pairing_busy(c))
			c->ops->security_request(c->arg, pdu[1]);
		return;
	case LE_PAIRING_PAIRING_KEYPRESS:
		if (le_pairing_busy(c))
			timer_reset(c);
		return;
	case LE_PAIRING_PAIRING_REQUEST:
		/* Only a Central initiates (Section 2.4). */
		if (!le_pairing_busy(c)) {
			uint8_t f[2] = { LE_PAIRING_PAIRING_FAILED,
			    LE_PAIRING_ERR_PAIRING_NOT_SUPPORTED };

			c->ops->send(c->arg, f, sizeof(f));
		} else
			fail(c, LE_PAIRING_ERR_UNSPECIFIED_REASON);
		return;
	}

	switch (c->state) {
	case LE_PAIRING_W4_RESPONSE:
		if (pdu[0] == LE_PAIRING_PAIRING_RESPONSE) {
			got_response(c, pdu);
			return;
		}
		break;
	case LE_PAIRING_LP_W4_CONFIRM:
	case LE_PAIRING_SC_W4_CONFIRM:
		if (pdu[0] == LE_PAIRING_PAIRING_CONFIRM) {
			got_confirm(c, pdu);
			return;
		}
		break;
	case LE_PAIRING_LP_W4_RANDOM:
		if (pdu[0] == LE_PAIRING_PAIRING_RANDOM) {
			legacy_got_random(c, pdu);
			return;
		}
		break;
	case LE_PAIRING_SC_W4_RANDOM:
		if (pdu[0] == LE_PAIRING_PAIRING_RANDOM) {
			sc_got_random(c, pdu);
			return;
		}
		break;
	case LE_PAIRING_SC_W4_PUBLIC_KEY:
		if (pdu[0] == LE_PAIRING_PAIRING_PUBLIC_KEY) {
			got_public_key(c, pdu);
			return;
		}
		break;
	case LE_PAIRING_SC_W4_DHKEY_CHECK:
		if (pdu[0] == LE_PAIRING_PAIRING_DHKEY_CHECK) {
			got_dhkey_check(c, pdu);
			return;
		}
		break;
	case LE_PAIRING_W4_KEYS:
		if (pdu[0] == c->expect) {
			got_key(c, pdu);
			return;
		}
		break;
	case LE_PAIRING_W4_AGREEMENT:
		break;			/* the device must wait for us */
	case LE_PAIRING_IDLE:
	case LE_PAIRING_DONE:
	case LE_PAIRING_FAILED:
		return;			/* nothing in progress: ignore */
	case LE_PAIRING_W4_ENCRYPTION:
		if (pdu[0] >= LE_PAIRING_ENCRYPTION_INFORMATION &&
		    pdu[0] <= LE_PAIRING_IDENTITY_ADDRESS_INFORMATION &&
		    c->npending < (int)nitems(c->pending)) {
			memcpy(c->pending[c->npending], pdu, len);
			c->pendlen[c->npending++] = len;
			return;
		}
		break;
	}
	fail(c, LE_PAIRING_ERR_UNSPECIFIED_REASON);
}
