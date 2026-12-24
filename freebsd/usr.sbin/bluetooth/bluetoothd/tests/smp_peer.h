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
 * A simulated Peripheral for tests: the responder side of each pairing
 * method of Bluetooth Core v7.0, Vol 3, Part H, Sections 2.3.5 and 3.6, on
 * le_crypto.c, with switches to make it misbehave.  Moved here from
 * le_pairing_test.c so that the engine's tests pair against it too.
 */

#ifndef _SMP_PEER_H_
#define	_SMP_PEER_H_

#include <stddef.h>
#include <stdint.h>

#include "le_crypto.h"

/* What the Peripheral is and how it misbehaves. */
struct smp_peer_cfg {
	uint8_t		io;
	int		sc;
	uint8_t		max_key;
	uint8_t		rdist;		/* keys it distributes */
	uint8_t		idist;
	int		wrong_passkey;	/* "user" types another number */
	int		bad_confirm;	/* send a wrong Cb / Sconfirm */
	int		bad_check;	/* send a wrong Eb */
	int		invalid_pk;	/* public key not on the curve */
	int		debug_pk;	/* use the debug key pair */
	int		short_pdu;	/* send a truncated Pairing Response */
	int		early_keys;	/* keys before the encryption event */
	int		silent;		/* never answer */
	int		hold;		/* the user does not agree yet */
	int		agree_inline;	/* agree inside the callback */
	uint8_t		enc_status;	/* controller result */
};

/* The Peripheral's state; tests read its keys and expect_key. */
struct smp_peer {
	const struct smp_peer_cfg *cfg;
	uint8_t		iat, ia[6], rat, ra[6];
	void		(*send)(const uint8_t *pdu, size_t len);
	uint32_t	shown_passkey;	/* what the Central showed */

	uint8_t		preq[7], pres[7];
	uint8_t		tk[16], srand[16], mconfirm[16];
	struct le_crypto_p256 *key;
	uint8_t		pkax[32], pkay[32], pkbx[32], pkby[32], dhkey[32];
	uint8_t		na[16], nb[16], cai[16];
	int		round;
	uint8_t		r[16];
	uint8_t		expect_key[16];	/* what the link should use */
	uint8_t		ltk[16], rand[8], irk[16], id[6];
	uint16_t	ediv;
};

extern struct smp_peer smp_peer;

/* cfg is read as the pairing goes, so a test may change it after this. */
void	smp_peer_reset(const struct smp_peer_cfg *cfg, uint8_t iat,
	    const uint8_t ia[6], uint8_t rat, const uint8_t ra[6],
	    void (*send)(const uint8_t *, size_t));
void	smp_peer_input(const uint8_t *pdu, size_t len);
/* Key distribution (Section 3.6.1), once the link is encrypted. */
void	smp_peer_distribute(void);
void	smp_peer_free(void);

#endif /* !_SMP_PEER_H_ */
