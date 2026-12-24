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
 * Cryptographic functions of the LE Security Manager (Bluetooth Core
 * v7.0, Vol 3, Part H, Section 2.2), and P-256 Diffie-Hellman for LE
 * Secure Connections (Vol 3, Part H, Section 2.3.5.6.1).
 *
 * Byte order.  Every value is passed in the order it has in an SMP PDU
 * and in HCI commands: least significant octet first (Vol 3, Part H,
 * Section 1.2.1, as the PDU figures in Section 3.5 show).  The
 * specification writes the functions with the most significant octet
 * first; the conversion is done here, so callers copy PDU fields in and
 * out as they are.  In particular:
 *
 *  - preq and pres are the 7 octets of the Pairing Request and Pairing
 *    Response commands, code octet first, as sent (Section 2.2.3).
 *  - iocap is octets 1 to 3 of the Pairing Request or Response: IO
 *    Capability, OOB data flag, AuthReq (Section 2.2.8).
 *  - Addresses are 6 octets, least significant first, like bdaddr_t, with
 *    the address type separately (0 public, 1 random).
 *
 * le_crypto_aes_cmac() is the exception: it is AES-CMAC on an octet string,
 * which has no integer byte order (RFC 4493; Section 2.2.5).
 *
 * The functions return 0 on success and -1 if libcrypto fails.
 */

#ifndef _LE_CRYPTO_H_
#define _LE_CRYPTO_H_

#include <stddef.h>
#include <stdint.h>

#define	LE_CRYPTO_KEY_SIZE	16	/* keys, nonces, confirm values */
#define	LE_CRYPTO_P256_SIZE	32	/* a P-256 coordinate or DHKey */
#define	LE_CRYPTO_ADDR_SIZE	6
#define	LE_CRYPTO_PAIRING_CMD_SIZE 7	/* Pairing Request or Response */
#define	LE_CRYPTO_IOCAP_SIZE	3

/* keyIDs for h6 (Vol 3, Part H, Sections 2.4.2.4 and 2.4.2.5) */
#define	LE_CRYPTO_KEYID_TMP1	0x746d7031	/* "tmp1" */
#define	LE_CRYPTO_KEYID_TMP2	0x746d7032	/* "tmp2" */
#define	LE_CRYPTO_KEYID_LEBR	0x6c656272	/* "lebr" */
#define	LE_CRYPTO_KEYID_BRLE	0x62726c65	/* "brle" */

struct le_crypto_p256;

/* AES-128 and AES-CMAC (Sections 2.2.1 and 2.2.5) */
int	le_crypto_e(const uint8_t k[LE_CRYPTO_KEY_SIZE],
	    const uint8_t in[LE_CRYPTO_KEY_SIZE],
	    uint8_t out[LE_CRYPTO_KEY_SIZE]);
int	le_crypto_aes_cmac(const uint8_t k[LE_CRYPTO_KEY_SIZE],
	    const uint8_t *m, size_t len, uint8_t mac[LE_CRYPTO_KEY_SIZE]);

/* Random address hash (Section 2.2.2) */
int	le_crypto_ah(const uint8_t irk[LE_CRYPTO_KEY_SIZE], const uint8_t r[3],
	    uint8_t hash[3]);

/* LE legacy pairing (Sections 2.2.3 and 2.2.4) */
int	le_crypto_c1(const uint8_t k[LE_CRYPTO_KEY_SIZE],
	    const uint8_t r[LE_CRYPTO_KEY_SIZE],
	    const uint8_t preq[LE_CRYPTO_PAIRING_CMD_SIZE],
	    const uint8_t pres[LE_CRYPTO_PAIRING_CMD_SIZE],
	    uint8_t iat, const uint8_t ia[LE_CRYPTO_ADDR_SIZE],
	    uint8_t rat, const uint8_t ra[LE_CRYPTO_ADDR_SIZE],
	    uint8_t confirm[LE_CRYPTO_KEY_SIZE]);
int	le_crypto_s1(const uint8_t k[LE_CRYPTO_KEY_SIZE],
	    const uint8_t r1[LE_CRYPTO_KEY_SIZE],
	    const uint8_t r2[LE_CRYPTO_KEY_SIZE],
	    uint8_t stk[LE_CRYPTO_KEY_SIZE]);

/* LE Secure Connections (Sections 2.2.6 to 2.2.11) */
int	le_crypto_f4(const uint8_t u[LE_CRYPTO_P256_SIZE],
	    const uint8_t v[LE_CRYPTO_P256_SIZE],
	    const uint8_t x[LE_CRYPTO_KEY_SIZE], uint8_t z,
	    uint8_t confirm[LE_CRYPTO_KEY_SIZE]);
int	le_crypto_f5(const uint8_t w[LE_CRYPTO_P256_SIZE],
	    const uint8_t n1[LE_CRYPTO_KEY_SIZE],
	    const uint8_t n2[LE_CRYPTO_KEY_SIZE],
	    uint8_t a1t, const uint8_t a1[LE_CRYPTO_ADDR_SIZE],
	    uint8_t a2t, const uint8_t a2[LE_CRYPTO_ADDR_SIZE],
	    uint8_t mackey[LE_CRYPTO_KEY_SIZE],
	    uint8_t ltk[LE_CRYPTO_KEY_SIZE]);
int	le_crypto_f6(const uint8_t w[LE_CRYPTO_KEY_SIZE],
	    const uint8_t n1[LE_CRYPTO_KEY_SIZE],
	    const uint8_t n2[LE_CRYPTO_KEY_SIZE],
	    const uint8_t r[LE_CRYPTO_KEY_SIZE],
	    const uint8_t iocap[LE_CRYPTO_IOCAP_SIZE],
	    uint8_t a1t, const uint8_t a1[LE_CRYPTO_ADDR_SIZE],
	    uint8_t a2t, const uint8_t a2[LE_CRYPTO_ADDR_SIZE],
	    uint8_t check[LE_CRYPTO_KEY_SIZE]);
int	le_crypto_g2(const uint8_t u[LE_CRYPTO_P256_SIZE],
	    const uint8_t v[LE_CRYPTO_P256_SIZE],
	    const uint8_t x[LE_CRYPTO_KEY_SIZE],
	    const uint8_t y[LE_CRYPTO_KEY_SIZE],
	    uint32_t *value);
int	le_crypto_h6(const uint8_t w[LE_CRYPTO_KEY_SIZE], uint32_t keyid,
	    uint8_t out[LE_CRYPTO_KEY_SIZE]);
int	le_crypto_h7(const uint8_t salt[LE_CRYPTO_KEY_SIZE],
	    const uint8_t w[LE_CRYPTO_KEY_SIZE],
	    uint8_t out[LE_CRYPTO_KEY_SIZE]);

/*
 * P-256 key pairs (Section 2.3.5.6.1).  Coordinates and the DHKey are
 * least significant octet first, as in the Pairing Public Key command
 * (Section 3.5.6).  le_crypto_p256_dhkey() fails if the peer's key is not
 * a valid point on the curve, which the specification requires the
 * receiver to check (Section 2.3.5.6.1).  Private values are between 1
 * and r / 2 (Vol 2, Part H, Section 7.6): le_crypto_p256_generate() makes
 * only such keys, and le_crypto_p256_import() refuses others.
 */
struct le_crypto_p256	*le_crypto_p256_generate(void);
struct le_crypto_p256	*le_crypto_p256_import(
			    const uint8_t priv[LE_CRYPTO_P256_SIZE],
			    const uint8_t x[LE_CRYPTO_P256_SIZE],
			    const uint8_t y[LE_CRYPTO_P256_SIZE]);
void			 le_crypto_p256_free(struct le_crypto_p256 *key);
int			 le_crypto_p256_public(const struct le_crypto_p256 *key,
			    uint8_t x[LE_CRYPTO_P256_SIZE],
			    uint8_t y[LE_CRYPTO_P256_SIZE]);
int			 le_crypto_p256_dhkey(const struct le_crypto_p256 *key,
			    const uint8_t px[LE_CRYPTO_P256_SIZE],
			    const uint8_t py[LE_CRYPTO_P256_SIZE],
			    uint8_t dhkey[LE_CRYPTO_P256_SIZE]);

#endif /* !_LE_CRYPTO_H_ */
