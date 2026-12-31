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
 * Tests for le_pairing.c, the Central side of the Security Manager Protocol.
 * A simulated Peripheral (smp_peer.c) runs the responder side of each
 * method from the specification (Bluetooth Core v7.0, Vol 3, Part H,
 * Sections 2.3.5 and 3.6) on le_crypto.c, and a simulated controller
 * checks that both sides arrive at the same key before reporting the link
 * encrypted.
 */

#include <sys/param.h>
#include <sys/endian.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <atf-c.h>

#include "le_pairing.h"
#include "smp_peer.h"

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
	struct smp_peer_cfg	cfg;
	struct queue		to_periph, to_central;

	/* Central's side as seen by the test */
	int		encrypt_req;
	uint8_t		enc_key[16];
	uint32_t	shown_passkey;
	int		npasskey;
	int		nagree, want_agree;
	struct le_pairing_conn *conn;
	int		paired, failed, how, nsecreq;
	int		sent_failed;	/* Pairing Failed sent, + reason */
	uint8_t		reason, secreq_auth;
	struct le_pairing_keys keys;
} S;

static const uint8_t IA[6] = { 0x11, 0x22, 0x33, 0x44, 0x55, 0x66 };
static const uint8_t RA[6] = { 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xc6 };
#define	IAT	0	/* public */
#define	RAT	1	/* random */

static void
push(struct queue *q, const uint8_t *b, size_t len)
{

	ATF_REQUIRE(len <= LE_PAIRING_MAX_PDU);
	ATF_REQUIRE(q->tail - q->head < QLEN);
	memcpy(q->q[q->tail % QLEN].b, b, len);
	q->q[q->tail % QLEN].len = len;
	q->tail++;
}

static int
pop(struct queue *q, struct pdu *p)
{

	if (q->head == q->tail)
		return (0);
	*p = q->q[q->head++ % QLEN];
	return (1);
}

/* The Peripheral's PDUs, for the Central. */
static void
to_central(const uint8_t *b, size_t len)
{

	push(&S.to_central, b, len);
}

/* --- The Central's callbacks --- */

static int
cb_send(void *arg __unused, const uint8_t *pdu, size_t len)
{

	if (pdu[0] == LE_PAIRING_PAIRING_FAILED && len == 2)
		S.sent_failed = 0x100 | pdu[1];
	push(&S.to_periph, pdu, len);
	return (0);
}

static int
cb_encrypt(void *arg __unused, const uint8_t ltk[16], uint16_t ediv,
    const uint8_t rand[8])
{
	static const uint8_t zero[8];

	ATF_CHECK_EQ(0, ediv);
	ATF_CHECK(memcmp(rand, zero, 8) == 0);
	memcpy(S.enc_key, ltk, 16);
	S.encrypt_req = 1;
	return (0);
}

static void
cb_passkey(void *arg __unused, uint32_t passkey)
{

	ATF_CHECK(passkey <= 999999);
	S.shown_passkey = passkey;
	smp_peer.shown_passkey = passkey;
	S.npasskey++;
}

static void
cb_needs_agreement(void *arg __unused)
{

	S.nagree++;
	if (S.cfg.agree_inline)
		ATF_CHECK(le_pairing_agree(S.conn) == 0);
	else
		S.want_agree = 1;
}

static void
cb_security_request(void *arg __unused, uint8_t auth)
{

	S.nsecreq++;
	S.secreq_auth = auth;
}

static void
cb_paired(void *arg __unused, const struct le_pairing_keys *keys)
{

	S.paired++;
	S.keys = *keys;
}

static void
cb_failed(void *arg __unused, int how, uint8_t reason)
{

	S.failed++;
	S.how = how;
	S.reason = reason;
}

static const struct le_pairing_ops ops = {
	.send = cb_send,
	.encrypt = cb_encrypt,
	.passkey = cb_passkey,
	.needs_agreement = cb_needs_agreement,
	.security_request = cb_security_request,
	.paired = cb_paired,
	.failed = cb_failed,
};

/* Pass PDUs both ways, and play the controller, until nothing moves. */
static void
run(struct le_pairing_conn *c)
{
	struct pdu p;
	int moved;

	do {
		moved = 0;
		while (pop(&S.to_periph, &p)) {
			smp_peer_input(p.b, p.len);
			moved = 1;
		}
		while (pop(&S.to_central, &p)) {
			le_pairing_input(c, p.b, p.len);
			moved = 1;
		}
		if (S.want_agree && !S.cfg.hold) {
			S.want_agree = 0;
			ATF_CHECK(le_pairing_agree(c) == 0);
			moved = 1;
		}
		if (S.encrypt_req) {
			S.encrypt_req = 0;
			moved = 1;
			if (S.cfg.enc_status == 0)
				ATF_CHECK_MSG(memcmp(S.enc_key,
				    smp_peer.expect_key, 16) == 0,
				    "both sides must use one key");
			if (S.cfg.early_keys) {
				smp_peer_distribute();
				while (pop(&S.to_central, &p))
					le_pairing_input(c, p.b, p.len);
			}
			le_pairing_encrypted(c, S.cfg.enc_status);
			if (!S.cfg.early_keys && S.cfg.enc_status == 0)
				smp_peer_distribute();
		}
	} while (moved);
}

static struct le_pairing_conn *
setup(uint8_t io, int sc)
{
	struct le_pairing_conn *c;

	memset(&S, 0, sizeof(S));
	S.cfg.io = io;
	S.cfg.sc = sc;
	S.cfg.max_key = 16;
	S.cfg.rdist = LE_PAIRING_DIST_ENC_KEY | LE_PAIRING_DIST_ID_KEY;
	smp_peer_reset(&S.cfg, IAT, IA, RAT, RA, to_central);
	ATF_REQUIRE((c = le_pairing_conn_new(&ops, NULL, IAT, IA, RAT, RA)) !=
	    NULL);
	S.conn = c;
	return (c);
}

static void
teardown(struct le_pairing_conn *c)
{

	le_pairing_conn_free(c);
	smp_peer_free();
}

static void
check_paired(int sc, int auth)
{

	ATF_REQUIRE_EQ_MSG(0, S.failed, "failed: how %d reason %#x", S.how,
	    S.reason);
	ATF_REQUIRE_EQ(1, S.paired);
	ATF_CHECK_EQ(sc, S.keys.sc);
	ATF_CHECK_EQ(auth, S.keys.authenticated);
	ATF_CHECK_EQ(16, S.keys.key_size);
	ATF_CHECK_EQ(1, S.keys.have_ltk);
	if (sc)
		ATF_CHECK(memcmp(S.keys.ltk, smp_peer.expect_key, 16) == 0);
	else {
		ATF_CHECK(memcmp(S.keys.ltk, smp_peer.ltk, 16) == 0);
		ATF_CHECK_EQ(smp_peer.ediv, S.keys.ediv);
		ATF_CHECK(memcmp(S.keys.rand, smp_peer.rand, 8) == 0);
	}
	ATF_CHECK_EQ(1, S.keys.have_irk);
	ATF_CHECK(memcmp(S.keys.irk, smp_peer.irk, 16) == 0);
	ATF_CHECK_EQ(1, S.keys.have_id_addr);
	ATF_CHECK_EQ(1, S.keys.id_addr_type);
	ATF_CHECK(memcmp(S.keys.id_addr, smp_peer.id, 6) == 0);
}

static void
check_failed(int how, uint8_t reason)
{

	ATF_CHECK_EQ(0, S.paired);
	ATF_REQUIRE_EQ(1, S.failed);
	ATF_CHECK_EQ_MSG(how, S.how, "how %d, wanted %d", S.how, how);
	ATF_CHECK_EQ_MSG(reason, S.reason, "reason %#x, wanted %#x",
	    S.reason, reason);
	/* A local failure is told to the peer (Section 3.5.5). */
	if (how == LE_PAIRING_FAIL_LOCAL)
		ATF_CHECK_EQ(0x100 | reason, S.sent_failed);
	else
		ATF_CHECK_EQ(0, S.sent_failed);
}

/* Our Pairing Request (Section 3.5.1). */
ATF_TC_WITHOUT_HEAD(pairing_request);
ATF_TC_BODY(pairing_request, tc)
{
	struct le_pairing_conn *c;
	struct pdu p;

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 0);
	S.cfg.silent = 1;
	ATF_REQUIRE(le_pairing_start(c) == 0);
	ATF_REQUIRE(pop(&S.to_periph, &p));
	ATF_REQUIRE_EQ(7, p.len);
	ATF_CHECK_EQ(LE_PAIRING_PAIRING_REQUEST, p.b[0]);
	ATF_CHECK_EQ(LE_PAIRING_IO_DISPLAY_ONLY, p.b[1]);
	ATF_CHECK_EQ(0, p.b[2]);
	ATF_CHECK_EQ(LE_PAIRING_AUTH_BONDING | LE_PAIRING_AUTH_MITM |
	    LE_PAIRING_AUTH_SC | LE_PAIRING_AUTH_CT2, p.b[3]);
	ATF_CHECK_EQ(16, p.b[4]);
	ATF_CHECK_EQ(0, p.b[5]);
	ATF_CHECK_EQ(LE_PAIRING_DIST_ENC_KEY | LE_PAIRING_DIST_ID_KEY, p.b[6]);
	ATF_CHECK(le_pairing_busy(c));
	ATF_CHECK(le_pairing_deadline(c) != 0);
	ATF_CHECK(le_pairing_start(c) == -1);		/* already pairing */
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(legacy_just_works);
ATF_TC_BODY(legacy_just_works, tc)
{
	struct le_pairing_conn *c;

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 0);
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	check_paired(0, 0);
	ATF_CHECK_EQ(0, S.npasskey);
	ATF_CHECK(!le_pairing_busy(c));
	ATF_CHECK_EQ(0, le_pairing_deadline(c));
	teardown(c);
}

/* Table 2.8: a keyboard gets Passkey Entry, unauthenticated in legacy. */
ATF_TC_WITHOUT_HEAD(legacy_passkey);
ATF_TC_BODY(legacy_passkey, tc)
{
	struct le_pairing_conn *c;

	c = setup(LE_PAIRING_IO_KEYBOARD_ONLY, 0);
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	ATF_CHECK_EQ(1, S.npasskey);
	check_paired(0, 0);
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(legacy_wrong_passkey);
ATF_TC_BODY(legacy_wrong_passkey, tc)
{
	struct le_pairing_conn *c;

	c = setup(LE_PAIRING_IO_KEYBOARD_DISPLAY, 0);
	S.cfg.wrong_passkey = 1;
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	/*
	 * The responder checks first, on LP_RAND_I (Section 2.3.5.5), and
	 * sends Pairing Failed.
	 */
	check_failed(LE_PAIRING_FAIL_REMOTE,
	    LE_PAIRING_ERR_CONFIRM_VALUE_FAILED);
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(legacy_bad_confirm);
ATF_TC_BODY(legacy_bad_confirm, tc)
{
	struct le_pairing_conn *c;

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 0);
	S.cfg.bad_confirm = 1;
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	check_failed(LE_PAIRING_FAIL_LOCAL,
	    LE_PAIRING_ERR_CONFIRM_VALUE_FAILED);
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(sc_just_works);
ATF_TC_BODY(sc_just_works, tc)
{
	struct le_pairing_conn *c;

	c = setup(LE_PAIRING_IO_DISPLAY_YES_NO, 1);
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	check_paired(1, 0);
	ATF_CHECK_EQ(0, S.npasskey);
	ATF_CHECK_EQ(0, S.keys.ediv);
	teardown(c);
}

/* Table 2.8: Secure Connections Passkey Entry is authenticated. */
ATF_TC_WITHOUT_HEAD(sc_passkey);
ATF_TC_BODY(sc_passkey, tc)
{
	struct le_pairing_conn *c;

	c = setup(LE_PAIRING_IO_KEYBOARD_ONLY, 1);
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	ATF_CHECK_EQ(1, S.npasskey);
	ATF_CHECK_EQ(20, smp_peer.round);
	check_paired(1, 1);
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(sc_wrong_passkey);
ATF_TC_BODY(sc_wrong_passkey, tc)
{
	struct le_pairing_conn *c;

	c = setup(LE_PAIRING_IO_KEYBOARD_DISPLAY, 1);
	S.cfg.wrong_passkey = 1;
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	/* Whichever side meets the differing bit first fails it. */
	ATF_CHECK_EQ(0, S.paired);
	ATF_REQUIRE_EQ(1, S.failed);
	ATF_CHECK(S.how == LE_PAIRING_FAIL_LOCAL ||
	    S.how == LE_PAIRING_FAIL_REMOTE);
	ATF_CHECK_EQ(LE_PAIRING_ERR_CONFIRM_VALUE_FAILED, S.reason);
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(sc_bad_confirm);
ATF_TC_BODY(sc_bad_confirm, tc)
{
	struct le_pairing_conn *c;

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.bad_confirm = 1;
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	check_failed(LE_PAIRING_FAIL_LOCAL,
	    LE_PAIRING_ERR_CONFIRM_VALUE_FAILED);
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(sc_bad_dhkey_check);
ATF_TC_BODY(sc_bad_dhkey_check, tc)
{
	struct le_pairing_conn *c;

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.bad_check = 1;
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	check_failed(LE_PAIRING_FAIL_LOCAL, LE_PAIRING_ERR_DHKEY_CHECK_FAILED);
	teardown(c);
}

/* Section 2.3.5.6.1 and 3.5.5: invalid key, DHKey Check Failed. */
ATF_TC_WITHOUT_HEAD(sc_invalid_public_key);
ATF_TC_BODY(sc_invalid_public_key, tc)
{
	struct le_pairing_conn *c;

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.invalid_pk = 1;
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	check_failed(LE_PAIRING_FAIL_LOCAL, LE_PAIRING_ERR_DHKEY_CHECK_FAILED);
	teardown(c);
}

/* Section 2.3.5.6.1: we are not in debug mode. */
ATF_TC_WITHOUT_HEAD(sc_debug_key_refused);
ATF_TC_BODY(sc_debug_key_refused, tc)
{
	struct le_pairing_conn *c;

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.debug_pk = 1;
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	check_failed(LE_PAIRING_FAIL_LOCAL, LE_PAIRING_ERR_INVALID_PARAMETERS);
	teardown(c);
}

/* Section 2.3.4: shorter keys are refused. */
ATF_TC_WITHOUT_HEAD(short_key_refused);
ATF_TC_BODY(short_key_refused, tc)
{
	struct le_pairing_conn *c;

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.max_key = 7;
	ATF_CHECK_EQ(0, le_pairing_key_size(c));	/* none before */
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	check_failed(LE_PAIRING_FAIL_LOCAL, LE_PAIRING_ERR_ENCRYPTION_KEY_SIZE);
	ATF_CHECK_EQ(7, le_pairing_key_size(c));	/* what it offered */
	teardown(c);
}

/* Section 3.6.1: the Peripheral may not add keys. */
ATF_TC_WITHOUT_HEAD(unrequested_keys_refused);
ATF_TC_BODY(unrequested_keys_refused, tc)
{
	struct le_pairing_conn *c;

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 0);
	S.cfg.idist = LE_PAIRING_DIST_ENC_KEY;
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	check_failed(LE_PAIRING_FAIL_LOCAL, LE_PAIRING_ERR_INVALID_PARAMETERS);
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(bad_length);
ATF_TC_BODY(bad_length, tc)
{
	struct le_pairing_conn *c;

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 0);
	S.cfg.short_pdu = 1;
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	check_failed(LE_PAIRING_FAIL_LOCAL, LE_PAIRING_ERR_INVALID_PARAMETERS);
	teardown(c);
}

/* Keys that overtake the encryption event are kept, not refused. */
ATF_TC_WITHOUT_HEAD(early_keys);
ATF_TC_BODY(early_keys, tc)
{
	struct le_pairing_conn *c;

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 0);
	S.cfg.early_keys = 1;
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	check_paired(0, 0);
	teardown(c);
}

/* Section 3.6.1: with no keys requested back, pairing ends at once. */
ATF_TC_WITHOUT_HEAD(no_keys_distributed);
ATF_TC_BODY(no_keys_distributed, tc)
{
	struct le_pairing_conn *c;

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.rdist = 0;
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	ATF_REQUIRE_EQ(1, S.paired);
	ATF_CHECK_EQ(1, S.keys.have_ltk);	/* SC: our own LTK */
	ATF_CHECK_EQ(0, S.keys.have_irk);
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(encryption_failure);
ATF_TC_BODY(encryption_failure, tc)
{
	struct le_pairing_conn *c;

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.enc_status = 0x06;	/* PIN or Key Missing */
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	check_failed(LE_PAIRING_FAIL_ENCRYPTION, 0x06);
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(remote_failure);
ATF_TC_BODY(remote_failure, tc)
{
	struct le_pairing_conn *c;
	uint8_t f[2] = {
		LE_PAIRING_PAIRING_FAILED, LE_PAIRING_ERR_PAIRING_NOT_SUPPORTED
	};

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.silent = 1;
	ATF_REQUIRE(le_pairing_start(c) == 0);
	le_pairing_input(c, f, sizeof(f));
	check_failed(LE_PAIRING_FAIL_REMOTE,
	    LE_PAIRING_ERR_PAIRING_NOT_SUPPORTED);
	ATF_CHECK(le_pairing_start(c) == 0);		/* may pair again */
	teardown(c);
}

/* Table 3.7: reserved reasons are treated as Unspecified Reason. */
ATF_TC_WITHOUT_HEAD(remote_failure_reserved);
ATF_TC_BODY(remote_failure_reserved, tc)
{
	static const struct {
		uint8_t	sent, seen;
	} v[] = {
		{ 0x00, LE_PAIRING_ERR_UNSPECIFIED_REASON },
		{ 0x11, LE_PAIRING_ERR_UNSPECIFIED_REASON },
		{ 0xff, LE_PAIRING_ERR_UNSPECIFIED_REASON },
		{ LE_PAIRING_ERR_BUSY, LE_PAIRING_ERR_BUSY },
	};
	struct le_pairing_conn *c;
	uint8_t f[2];
	size_t i;

	for (i = 0; i < nitems(v); i++) {
		c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1);
		S.cfg.silent = 1;
		ATF_REQUIRE(le_pairing_start(c) == 0);
		f[0] = LE_PAIRING_PAIRING_FAILED;
		f[1] = v[i].sent;
		le_pairing_input(c, f, sizeof(f));
		check_failed(LE_PAIRING_FAIL_REMOTE, v[i].seen);
		teardown(c);
	}
}

/* Section 3.4: after a timeout, nothing more on this link. */
ATF_TC_WITHOUT_HEAD(timeout);
ATF_TC_BODY(timeout, tc)
{
	struct le_pairing_conn *c;
	struct pdu p;

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.silent = 1;
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	le_pairing_timeout(c);
	check_failed(LE_PAIRING_FAIL_TIMEOUT, 0);
	ATF_CHECK_EQ(0, le_pairing_deadline(c));
	while (pop(&S.to_periph, &p))
		;
	ATF_CHECK(le_pairing_start(c) == -1);
	ATF_CHECK(le_pairing_reject(c, LE_PAIRING_ERR_PAIRING_NOT_SUPPORTED) ==
	    -1);
	ATF_CHECK(!pop(&S.to_periph, &p));
	teardown(c);
}

/*
 * Roadmap 3.11, rule 4: Just Works waits for the user.  Nothing more is
 * sent until le_pairing_agree(), and then pairing finishes.
 */
ATF_TC_WITHOUT_HEAD(agreement_stop);
ATF_TC_BODY(agreement_stop, tc)
{
	struct le_pairing_conn *c;
	struct pdu p;
	int sc;

	for (sc = 0; sc <= 1; sc++) {
		c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, sc);
		S.cfg.hold = 1;
		ATF_REQUIRE(le_pairing_start(c) == 0);
		run(c);
		ATF_CHECK_EQ(1, S.nagree);
		ATF_CHECK(le_pairing_busy(c));
		ATF_CHECK(le_pairing_deadline(c) != 0);
		ATF_CHECK_EQ(0, S.paired);
		ATF_CHECK_EQ(0, S.failed);
		ATF_CHECK(!pop(&S.to_periph, &p));
		ATF_CHECK(le_pairing_agree(c) == 0);
		run(c);
		check_paired(sc, 0);
		ATF_CHECK_EQ(1, S.nagree);
		/* Nothing is left to agree to. */
		ATF_CHECK(le_pairing_agree(c) == -1);
		teardown(c);
	}
}

/* The daemon may agree from inside the callback. */
ATF_TC_WITHOUT_HEAD(agreement_inline);
ATF_TC_BODY(agreement_inline, tc)
{
	struct le_pairing_conn *c;
	int sc;

	for (sc = 0; sc <= 1; sc++) {
		c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, sc);
		S.cfg.agree_inline = 1;
		ATF_REQUIRE(le_pairing_start(c) == 0);
		run(c);
		ATF_CHECK_EQ(1, S.nagree);
		check_paired(sc, 0);
		teardown(c);
	}
}

/* Refusing sends Pairing Failed with the caller's reason. */
ATF_TC_WITHOUT_HEAD(agreement_refused);
ATF_TC_BODY(agreement_refused, tc)
{
	struct le_pairing_conn *c;

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.hold = 1;
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	ATF_REQUIRE_EQ(1, S.nagree);
	ATF_CHECK(le_pairing_reject(c, LE_PAIRING_ERR_AUTH_REQUIREMENTS) == 0);
	check_failed(LE_PAIRING_FAIL_LOCAL, LE_PAIRING_ERR_AUTH_REQUIREMENTS);
	ATF_CHECK(!le_pairing_busy(c));
	ATF_CHECK_EQ(0, le_pairing_deadline(c));
	ATF_CHECK(le_pairing_agree(c) == -1);
	teardown(c);
}

/* Section 3.4: the timer keeps running while the engine waits. */
ATF_TC_WITHOUT_HEAD(agreement_timeout);
ATF_TC_BODY(agreement_timeout, tc)
{
	struct le_pairing_conn *c;
	time_t t;

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.hold = 1;
	ATF_REQUIRE(le_pairing_start(c) == 0);
	t = le_pairing_deadline(c);
	run(c);
	ATF_REQUIRE_EQ(1, S.nagree);
	ATF_CHECK_EQ(t, le_pairing_deadline(c));	/* not restarted */
	le_pairing_timeout(c);
	check_failed(LE_PAIRING_FAIL_TIMEOUT, 0);
	ATF_CHECK(le_pairing_agree(c) == -1);
	ATF_CHECK(le_pairing_reject(c, LE_PAIRING_ERR_AUTH_REQUIREMENTS) ==
	    -1);
	teardown(c);
}

/* A message from the device while we wait ends the pairing. */
ATF_TC_WITHOUT_HEAD(agreement_unexpected_pdu);
ATF_TC_BODY(agreement_unexpected_pdu, tc)
{
	struct le_pairing_conn *c;
	uint8_t v[1 + 16];

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.hold = 1;
	ATF_REQUIRE(le_pairing_start(c) == 0);
	run(c);
	ATF_REQUIRE_EQ(1, S.nagree);
	memset(v, 0, sizeof(v));
	v[0] = LE_PAIRING_PAIRING_CONFIRM;
	le_pairing_input(c, v, sizeof(v));
	check_failed(LE_PAIRING_FAIL_LOCAL, LE_PAIRING_ERR_UNSPECIFIED_REASON);
	ATF_CHECK(le_pairing_agree(c) == -1);
	teardown(c);
}

/* Passkey Entry needs no agreement: typing the code is the user's part. */
ATF_TC_WITHOUT_HEAD(no_agreement_for_passkey);
ATF_TC_BODY(no_agreement_for_passkey, tc)
{
	struct le_pairing_conn *c;
	int sc;

	for (sc = 0; sc <= 1; sc++) {
		c = setup(LE_PAIRING_IO_KEYBOARD_ONLY, sc);
		S.cfg.hold = 1;
		ATF_REQUIRE(le_pairing_start(c) == 0);
		run(c);
		ATF_CHECK_EQ(0, S.nagree);
		check_paired(sc, sc);
		teardown(c);
	}
}

/* Section 2.4.6: reported when idle, ignored while pairing. */
ATF_TC_WITHOUT_HEAD(security_request);
ATF_TC_BODY(security_request, tc)
{
	struct le_pairing_conn *c;
	uint8_t sr[2] = { LE_PAIRING_SECURITY_REQUEST,
	    LE_PAIRING_AUTH_BONDING | LE_PAIRING_AUTH_MITM };

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.silent = 1;
	le_pairing_input(c, sr, sizeof(sr));
	ATF_CHECK_EQ(1, S.nsecreq);
	ATF_CHECK_EQ(LE_PAIRING_AUTH_BONDING | LE_PAIRING_AUTH_MITM,
	    S.secreq_auth);
	ATF_REQUIRE(le_pairing_start(c) == 0);
	le_pairing_input(c, sr, sizeof(sr));
	ATF_CHECK_EQ(1, S.nsecreq);
	ATF_CHECK_EQ(0, S.failed);
	teardown(c);
}

/* Section 3.3: reserved codes are ignored. */
ATF_TC_WITHOUT_HEAD(reserved_code_ignored);
ATF_TC_BODY(reserved_code_ignored, tc)
{
	struct le_pairing_conn *c;
	uint8_t x[3] = { 0x0a, 1, 2 };

	c = setup(LE_PAIRING_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.silent = 1;
	ATF_REQUIRE(le_pairing_start(c) == 0);
	le_pairing_input(c, x, sizeof(x));
	x[0] = 0x7f;
	le_pairing_input(c, x, sizeof(x));
	ATF_CHECK_EQ(0, S.failed);
	ATF_CHECK(le_pairing_busy(c));
	teardown(c);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, pairing_request);
	ATF_TP_ADD_TC(tp, legacy_just_works);
	ATF_TP_ADD_TC(tp, legacy_passkey);
	ATF_TP_ADD_TC(tp, legacy_wrong_passkey);
	ATF_TP_ADD_TC(tp, legacy_bad_confirm);
	ATF_TP_ADD_TC(tp, sc_just_works);
	ATF_TP_ADD_TC(tp, sc_passkey);
	ATF_TP_ADD_TC(tp, sc_wrong_passkey);
	ATF_TP_ADD_TC(tp, sc_bad_confirm);
	ATF_TP_ADD_TC(tp, sc_bad_dhkey_check);
	ATF_TP_ADD_TC(tp, sc_invalid_public_key);
	ATF_TP_ADD_TC(tp, sc_debug_key_refused);
	ATF_TP_ADD_TC(tp, short_key_refused);
	ATF_TP_ADD_TC(tp, unrequested_keys_refused);
	ATF_TP_ADD_TC(tp, bad_length);
	ATF_TP_ADD_TC(tp, early_keys);
	ATF_TP_ADD_TC(tp, no_keys_distributed);
	ATF_TP_ADD_TC(tp, encryption_failure);
	ATF_TP_ADD_TC(tp, remote_failure);
	ATF_TP_ADD_TC(tp, remote_failure_reserved);
	ATF_TP_ADD_TC(tp, agreement_stop);
	ATF_TP_ADD_TC(tp, agreement_inline);
	ATF_TP_ADD_TC(tp, agreement_refused);
	ATF_TP_ADD_TC(tp, agreement_timeout);
	ATF_TP_ADD_TC(tp, agreement_unexpected_pdu);
	ATF_TP_ADD_TC(tp, no_agreement_for_passkey);
	ATF_TP_ADD_TC(tp, timeout);
	ATF_TP_ADD_TC(tp, security_request);
	ATF_TP_ADD_TC(tp, reserved_code_ignored);

	return (atf_no_error());
}
