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
 * Reading the base stack's pairings, for the import of task G12: the
 * text of hcsecd's /etc/bluetooth/hcsecd.conf and /var/db/hcsecd.keys,
 * as hcsecd itself reads them (PROVENANCE K595).  It only parses: the
 * files come from bluetoothd.casper, the records are made by the daemon.
 */

#ifndef _HCSECD_IMPORT_H_
#define	_HCSECD_IMPORT_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define	HCSECD_MAX		64	/* entries kept; more are counted */
#define	HCSECD_NAME_MAX		248	/* as DEVICE_STORE_NAME_MAX */
#define	HCSECD_KEY_SIZE		16
#define	HCSECD_FILE_MAX		65536	/* larger files are not read */

struct hcsecd_entry {
	uint8_t		addr[6];		/* LSB first, as HCI */
	uint8_t		name[HCSECD_NAME_MAX];
	size_t		name_len;
	uint8_t		key[HCSECD_KEY_SIZE];
	bool		has_key;
	bool		has_pin;		/* only counted: no PIN is kept */
};

struct hcsecd_result {
	struct hcsecd_entry e[HCSECD_MAX];
	size_t		n;
	bool		conf_bad;	/* not parsed: nothing from it */
	unsigned	no_addr;	/* entries without an address */
	unsigned	dup;		/* second entries for one address */
	unsigned	bad_key;	/* keys not of 16 octets */
	unsigned	too_many;	/* entries past HCSECD_MAX */
	unsigned	example;	/* FreeBSD's shipped example key */
	unsigned	keys_bad;	/* key file lines not understood */
	unsigned	keys_unknown;	/* key file lines for no entry */
};

/*
 * Parse both files, either of which may be absent (NULL, or length 0).
 * A configuration that does not parse gives nothing, as hcsecd refuses
 * it; the key file, read after it, gives keys to its entries only, a
 * line replacing the configuration's key, as in hcsecd.
 */
void	hcsecd_parse(const char *conf, size_t clen, const char *keys,
	    size_t klen, struct hcsecd_result *r);

#endif /* !_HCSECD_IMPORT_H_ */
