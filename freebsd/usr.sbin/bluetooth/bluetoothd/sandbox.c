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


/* The sandbox: see sandbox.h. */

#include <sys/types.h>
#include <sys/capsicum.h>

#include <capsicum_helpers.h>
#include <errno.h>
#include <grp.h>
#include <stdint.h>
#include <unistd.h>

#include "device_store.h"
#include "le_crypto.h"
#include "sandbox.h"

int
sandbox_prepare(void)
{
	static const uint8_t zero[LE_CRYPTO_KEY_SIZE];
	uint8_t x[LE_CRYPTO_P256_SIZE], y[LE_CRYPTO_P256_SIZE];
	uint8_t dh[LE_CRYPTO_P256_SIZE], out[LE_CRYPTO_KEY_SIZE];
	struct le_crypto_p256 *key;
	int error;

	/*
	 * One of each kind of operation pairing uses (le_crypto.h): a key
	 * pair, a DHKey with it, AES-CMAC and AES, so that OpenSSL has read
	 * its configuration and fetched its algorithms.
	 */
	/* le_crypto.c returns -1 or NULL, and no errno. */
	if ((key = le_crypto_p256_generate()) == NULL)
		return (EIO);
	error = le_crypto_p256_public(key, x, y);
	if (error == 0)
		error = le_crypto_p256_dhkey(key, x, y, dh);
	le_crypto_p256_free(key);
	if (error == 0)
		error = le_crypto_aes_cmac(zero, zero, sizeof(zero), out);
	if (error == 0)
		error = le_crypto_e(zero, zero, out);
	if (error != 0)
		return (EIO);
	caph_cache_tzdata();
	caph_cache_catpages();
	return (0);
}

int
sandbox_drop(uid_t uid, gid_t gid)
{
	/* A _bluetooth of uid or gid 0 would leave it root. */
	if (uid == 0 || gid == 0)
		return (EINVAL);
	if (setgroups(1, &gid) != 0 || setgid(gid) != 0 || setuid(uid) != 0)
		return (errno);
	/* That it cannot be undone. */
	if (setuid(0) == 0)
		return (EPERM);
	return (0);
}

static int
limit(int fd, const cap_rights_t *r)
{
	if (fd >= 0 && cap_rights_limit(fd, r) != 0)
		return (errno);
	return (0);
}

int
sandbox_limit(const struct sandbox *sb)
{
	cap_rights_t r;
	int i, error;

	/*
	 * The store: the adapter's directory is made and opened from it,
	 * and gets its rights, so the store has those and CAP_MKDIRAT.
	 */
	cap_rights_init(&r, DEVICE_STORE_RIGHTS);
	cap_rights_set(&r, CAP_MKDIRAT);
	if ((error = limit(sb->store, &r)) != 0)
		return (error);
	/*
	 * The client socket: accepted sockets get its rights (K44), and
	 * client.c accepts, reads with recvmsg, sends, asks LOCAL_PEERCRED
	 * and waits with kevent.
	 */
	cap_rights_init(&r, CAP_ACCEPT, CAP_RECV, CAP_SEND, CAP_GETSOCKOPT,
	    CAP_EVENT);
	if ((error = limit(sb->listen, &r)) != 0)
		return (error);
	/*
	 * Settings files: read through stdio, which asks fstat, and
	 * fdopen(3), which asks fcntl F_GETFL (lib/libc/stdio/fdopen.c);
	 * that needs CAP_FCNTL, narrowed to it alone (rights(4)).
	 */
	cap_rights_init(&r, CAP_READ, CAP_FSTAT, CAP_FCNTL);
	for (i = 0; i < SANDBOX_CONF_MAX; i++) {
		if ((error = limit(sb->conf[i], &r)) != 0)
			return (error);
		if (sb->conf[i] >= 0 &&
		    cap_fcntls_limit(sb->conf[i], CAP_FCNTL_GETFL) != 0)
			return (errno);
	}
	if (caph_limit_stdio() != 0)
		return (errno);
	return (0);
}

int
sandbox_enter(void)
{
	u_int mode;

	/*
	 * Not caph_enter(), which reports success on a kernel without
	 * capability mode (capsicum_helpers.h); and checked afterwards.
	 */
	if (cap_enter() != 0)
		return (errno);
	if (cap_getmode(&mode) != 0)
		return (errno);
	return (mode != 0 ? 0 : ENOTCAPABLE);
}
