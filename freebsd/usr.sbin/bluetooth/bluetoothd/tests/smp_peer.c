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
 * The simulated Peripheral of smp_peer.h.
 */

#include <sys/param.h>
#include <sys/endian.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <atf-c.h>

#include "le_pairing.h"
#include "smp_peer.h"

#define	P	smp_peer

struct smp_peer smp_peer;

struct pdu {
	uint8_t		b[LE_PAIRING_MAX_PDU];
	size_t		len;
};

static void
psend(uint8_t code, const uint8_t *v, size_t len)
{
	uint8_t b[LE_PAIRING_MAX_PDU];

	b[0] = code;
	memcpy(&b[1], v, len);
	P.send(b, len + 1);
}

static void
pfail(uint8_t reason)
{

	psend(LE_PAIRING_PAIRING_FAILED, &reason, 1);
}


static uint32_t
typed_passkey(void)
{

	return (P.cfg->wrong_passkey ? (P.shown_passkey + 1) % 1000000 :
	    P.shown_passkey);
}

static void
passkey_r(uint8_t r[16], uint32_t passkey)
{

	memset(r, 0, 16);
	le32enc(r, passkey);
}

static void
p_request(const struct pdu *p)
{
	uint8_t auth;

	memcpy(P.preq, p->b, 7);
	auth = LE_PAIRING_AUTH_BONDING | (P.cfg->sc ? LE_PAIRING_AUTH_SC : 0);
	P.pres[0] = LE_PAIRING_PAIRING_RESPONSE;
	P.pres[1] = P.cfg->io;
	P.pres[2] = 0;
	P.pres[3] = auth;
	P.pres[4] = P.cfg->max_key;
	P.pres[5] = P.cfg->idist;
	P.pres[6] = P.cfg->rdist;
	P.send(P.pres, P.cfg->short_pdu ? 6 : 7);
}

/* Legacy (Section 2.3.5.5), responder side. */
static void
p_legacy_confirm(const struct pdu *p)
{
	uint8_t sconfirm[16];

	memcpy(P.mconfirm, &p->b[1], 16);
	memset(P.tk, 0, 16);
	if (P.cfg->io == LE_PAIRING_IO_KEYBOARD_ONLY ||
	    P.cfg->io == LE_PAIRING_IO_KEYBOARD_DISPLAY)
		passkey_r(P.tk, typed_passkey());
	arc4random_buf(P.srand, 16);
	ATF_REQUIRE(le_crypto_c1(P.tk, P.srand, P.preq, P.pres, P.iat, P.ia,
	    P.rat, P.ra, sconfirm) == 0);
	if (P.cfg->bad_confirm)
		sconfirm[0] ^= 1;
	psend(LE_PAIRING_PAIRING_CONFIRM, sconfirm, 16);
}

static void
p_legacy_random(const struct pdu *p)
{
	uint8_t c[16];

	ATF_REQUIRE(le_crypto_c1(P.tk, &p->b[1], P.preq, P.pres, P.iat, P.ia,
	    P.rat, P.ra, c) == 0);
	if (memcmp(c, P.mconfirm, 16) != 0) {
		pfail(LE_PAIRING_ERR_CONFIRM_VALUE_FAILED);
		return;
	}
	psend(LE_PAIRING_PAIRING_RANDOM, P.srand, 16);
	ATF_REQUIRE(le_crypto_s1(P.tk, P.srand, &p->b[1], P.expect_key) == 0);
}

/* Secure Connections (Section 2.3.5.6), responder side. */
static int
p_passkey_method(void)
{

	return (P.cfg->io == LE_PAIRING_IO_KEYBOARD_ONLY ||
	    P.cfg->io == LE_PAIRING_IO_KEYBOARD_DISPLAY);
}

static void
p_sc_round(void)
{
	uint8_t cb[16], z;

	arc4random_buf(P.nb, 16);
	z = p_passkey_method() ? 0x80 | ((typed_passkey() >> P.round) & 1) : 0;
	ATF_REQUIRE(le_crypto_f4(P.pkbx, P.pkax, P.nb, z, cb) == 0);
	if (P.cfg->bad_confirm)
		cb[0] ^= 1;
	psend(LE_PAIRING_PAIRING_CONFIRM, cb, 16);
}

static void
p_public_key(const struct pdu *p)
{
	/* Vol 2, Part G, 7.1.2, data set 1: A is the debug key pair. */
	static const uint8_t dpriv[32] = {
		0xbd, 0x1a, 0x3c, 0xcd, 0xa6, 0xb8, 0x99, 0x58,
		0x99, 0xb7, 0x40, 0xeb, 0x7b, 0x60, 0xff, 0x4a,
		0x50, 0x3f, 0x10, 0xd2, 0xe3, 0xb3, 0xc9, 0x74,
		0x38, 0x5f, 0xc5, 0xa3, 0xd4, 0xf6, 0x49, 0x3f };
	static const uint8_t dx[32] = {
		0xe6, 0x9d, 0x35, 0x0e, 0x48, 0x01, 0x03, 0xcc,
		0xdb, 0xfd, 0xf4, 0xac, 0x11, 0x91, 0xf4, 0xef,
		0xb9, 0xa5, 0xf9, 0xe9, 0xa7, 0x83, 0x2c, 0x5e,
		0x2c, 0xbe, 0x97, 0xf2, 0xd2, 0x03, 0xb0, 0x20 };
	static const uint8_t dy[32] = {
		0x8b, 0xd2, 0x89, 0x15, 0xd0, 0x8e, 0x1c, 0x74,
		0x24, 0x30, 0xed, 0x8f, 0xc2, 0x45, 0x63, 0x76,
		0x5c, 0x15, 0x52, 0x5a, 0xbf, 0x9a, 0x32, 0x63,
		0x6d, 0xeb, 0x2a, 0x65, 0x49, 0x9c, 0x80, 0xdc };
	uint8_t b[64];

	memcpy(P.pkax, &p->b[1], 32);
	memcpy(P.pkay, &p->b[33], 32);
	if (P.cfg->debug_pk)
		P.key = le_crypto_p256_import(dpriv, dx, dy);
	else
		P.key = le_crypto_p256_generate();
	ATF_REQUIRE(P.key != NULL);
	ATF_REQUIRE(le_crypto_p256_public(P.key, P.pkbx, P.pkby) == 0);
	ATF_REQUIRE(le_crypto_p256_dhkey(P.key, P.pkax, P.pkay, P.dhkey) == 0);
	memcpy(b, P.pkbx, 32);
	memcpy(&b[32], P.pkby, 32);
	if (P.cfg->invalid_pk)
		b[32] ^= 1;
	psend(LE_PAIRING_PAIRING_PUBLIC_KEY, b, 64);

	P.round = 0;
	if (!p_passkey_method())
		p_sc_round();		/* Just Works: Cb first (Figure 2.3) */
}

static void
p_sc_confirm(const struct pdu *p)
{

	/* Passkey Entry: Cai arrives, we answer with Cbi (Figure 2.4). */
	memcpy(P.cai, &p->b[1], 16);
	p_sc_round();
}

static void
p_sc_random(const struct pdu *p)
{
	uint8_t c[16], z;

	memcpy(P.na, &p->b[1], 16);
	if (p_passkey_method()) {
		z = 0x80 | ((typed_passkey() >> P.round) & 1);
		ATF_REQUIRE(le_crypto_f4(P.pkax, P.pkbx, P.na, z, c) == 0);
		if (memcmp(c, P.cai, 16) != 0) {
			pfail(LE_PAIRING_ERR_CONFIRM_VALUE_FAILED);
			return;
		}
		P.round++;
	}
	psend(LE_PAIRING_PAIRING_RANDOM, P.nb, 16);
}

static void
p_dhkey_check(const struct pdu *p)
{
	uint8_t mackey[16], ltk[16], ea[16], eb[16];

	memset(P.r, 0, 16);
	if (p_passkey_method())
		passkey_r(P.r, typed_passkey());
	ATF_REQUIRE(le_crypto_f5(P.dhkey, P.na, P.nb, P.iat, P.ia, P.rat, P.ra,
	    mackey, ltk) == 0);
	ATF_REQUIRE(le_crypto_f6(mackey, P.na, P.nb, P.r, &P.preq[1], P.iat,
	    P.ia, P.rat, P.ra, ea) == 0);
	if (memcmp(ea, &p->b[1], 16) != 0) {
		pfail(LE_PAIRING_ERR_DHKEY_CHECK_FAILED);
		return;
	}
	ATF_REQUIRE(le_crypto_f6(mackey, P.nb, P.na, P.r, &P.pres[1], P.rat,
	    P.ra, P.iat, P.ia, eb) == 0);
	if (P.cfg->bad_check)
		eb[0] ^= 1;
	psend(LE_PAIRING_PAIRING_DHKEY_CHECK, eb, 16);
	memcpy(P.expect_key, ltk, 16);
}

/* Key distribution (Section 3.6.1), after encryption. */
void
smp_peer_distribute(void)
{
	uint8_t b[10], a[7];

	if (!P.cfg->sc && (P.cfg->rdist & LE_PAIRING_DIST_ENC_KEY)) {
		arc4random_buf(P.ltk, 16);
		arc4random_buf(P.rand, 8);
		P.ediv = 0xbeef;
		psend(LE_PAIRING_ENCRYPTION_INFORMATION, P.ltk, 16);
		le16enc(b, P.ediv);
		memcpy(&b[2], P.rand, 8);
		psend(LE_PAIRING_CENTRAL_IDENTIFICATION, b, 10);
	}
	if (P.cfg->rdist & LE_PAIRING_DIST_ID_KEY) {
		arc4random_buf(P.irk, 16);
		memcpy(P.id, P.ra, 6);
		P.id[5] |= 0xc0;		/* static random */
		psend(LE_PAIRING_IDENTITY_INFORMATION, P.irk, 16);
		a[0] = 1;
		memcpy(&a[1], P.id, 6);
		psend(LE_PAIRING_IDENTITY_ADDRESS_INFORMATION, a, 7);
	}
}

static void
periph_input(const struct pdu *p)
{

	if (P.cfg->silent)
		return;
	switch (p->b[0]) {
	case LE_PAIRING_PAIRING_REQUEST:
		p_request(p);
		break;
	case LE_PAIRING_PAIRING_CONFIRM:
		if (P.cfg->sc)
			p_sc_confirm(p);
		else
			p_legacy_confirm(p);
		break;
	case LE_PAIRING_PAIRING_RANDOM:
		if (P.cfg->sc)
			p_sc_random(p);
		else
			p_legacy_random(p);
		break;
	case LE_PAIRING_PAIRING_PUBLIC_KEY:
		p_public_key(p);
		break;
	case LE_PAIRING_PAIRING_DHKEY_CHECK:
		p_dhkey_check(p);
		break;
	case LE_PAIRING_PAIRING_FAILED:
		break;
	default:
		atf_tc_fail("peripheral got unexpected code %#x", p->b[0]);
	}
}


void
smp_peer_reset(const struct smp_peer_cfg *cfg, uint8_t iat,
    const uint8_t ia[6], uint8_t rat, const uint8_t ra[6],
    void (*send)(const uint8_t *, size_t))
{

	smp_peer_free();
	memset(&P, 0, sizeof(P));
	P.cfg = cfg;
	P.iat = iat;
	memcpy(P.ia, ia, 6);
	P.rat = rat;
	memcpy(P.ra, ra, 6);
	P.send = send;
}

void
smp_peer_input(const uint8_t *pdu, size_t len)
{
	struct pdu p;

	ATF_REQUIRE(len >= 1 && len <= sizeof(p.b));
	memcpy(p.b, pdu, len);
	p.len = len;
	periph_input(&p);
}

void
smp_peer_free(void)
{

	le_crypto_p256_free(P.key);
	P.key = NULL;
}
