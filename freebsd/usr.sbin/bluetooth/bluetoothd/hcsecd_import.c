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
 * hcsecd's files, read as hcsecd reads them (PROVENANCE K595): the
 * configuration's tokens are those of its lexer.l, its grammar that of
 * parser.y; the key file's lines those parser.y writes.  Where hcsecd's
 * lexer would skip a character it does not know, this refuses the file:
 * the import is then skipped, never half done.
 */

#include <string.h>

#include "hcsecd_import.h"

enum tok {
	T_END, T_ERR, T_SEMI, T_OPEN, T_CLOSE, T_DEVICE, T_BDADDR, T_NAME,
	T_KEY, T_NOKEY, T_PIN, T_NOPIN, T_ADDRSTR, T_HEXSTR, T_STR
};

struct lex {
	const char	*p, *end;
	const char	*s;		/* the token's text */
	size_t		 len;
};

static int
hexval(char c)
{
	if (c >= '0' && c <= '9')
		return (c - '0');
	if (c >= 'a' && c <= 'f')
		return (c - 'a' + 10);
	if (c >= 'A' && c <= 'F')
		return (c - 'A' + 10);
	return (-1);
}

static bool
is_word(char c)
{
	return ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
	    (c >= '0' && c <= '9') || c == '_');
}

/* "xx:xx:xx:xx:xx:xx" at p, 17 characters, MSB first as bt_ntoa(). */
static bool
addr_at(const char *p, size_t avail, uint8_t addr[6])
{
	int i, h, l;

	if (avail < 17)
		return (false);
	for (i = 0; i < 6; i++) {
		if ((h = hexval(p[3 * i])) < 0 ||
		    (l = hexval(p[3 * i + 1])) < 0 ||
		    (i < 5 && p[3 * i + 2] != ':'))
			return (false);
		addr[5 - i] = (uint8_t)(h << 4 | l);
	}
	return (true);
}

static enum tok
next(struct lex *x)
{
	static const struct {
		const char	*w;
		enum tok	 t;
	} words[] = {
		{ "device", T_DEVICE }, { "bdaddr", T_BDADDR },
		{ "name", T_NAME }, { "key", T_KEY }, { "nokey", T_NOKEY },
		{ "pin", T_PIN }, { "nopin", T_NOPIN },
	};
	uint8_t a[6];
	const char *q;
	size_t i, n;

	for (;;) {
		while (x->p < x->end && (*x->p == ' ' || *x->p == '\t' ||
		    *x->p == '\n'))
			x->p++;
		if (x->p < x->end && *x->p == '#') {	/* to the line's end */
			while (x->p < x->end && *x->p != '\n')
				x->p++;
			continue;
		}
		break;
	}
	if (x->p >= x->end)
		return (T_END);
	x->s = x->p;
	switch (*x->p) {
	case ';':
		x->p++;
		return (T_SEMI);
	case '{':
		x->p++;
		return (T_OPEN);
	case '}':
		x->p++;
		return (T_CLOSE);
	case '"':
		/* \".+\": to the last quote on the line, at least one between. */
		for (q = NULL, i = 1; x->p + i < x->end && x->p[i] != '\n'; i++)
			if (x->p[i] == '"' && i >= 2)
				q = x->p + i;
		if (q == NULL)
			return (T_ERR);
		x->s = x->p + 1;
		x->len = (size_t)(q - x->s);
		x->p = q + 1;
		return (T_STR);
	}
	n = (size_t)(x->end - x->p);
	if (addr_at(x->p, n, a) && (n == 17 || !is_word(x->p[17]))) {
		x->len = 17;
		x->p += 17;
		return (T_ADDRSTR);
	}
	if (n >= 4 && x->p[0] == '0' && x->p[1] == 'x') {
		for (i = 2; i + 1 < n && hexval(x->p[i]) >= 0 &&
		    hexval(x->p[i + 1]) >= 0; i += 2)
			;
		if (i == 2 || (i < n && is_word(x->p[i])))
			return (T_ERR);
		x->s = x->p + 2;
		x->len = i - 2;
		x->p += i;
		return (T_HEXSTR);
	}
	for (i = 0; i < sizeof(words) / sizeof(words[0]); i++) {
		size_t wl = strlen(words[i].w);

		if (n >= wl && memcmp(x->p, words[i].w, wl) == 0 &&
		    (n == wl || !is_word(x->p[wl]))) {
			x->p += wl;
			return (words[i].t);
		}
	}
	return (T_ERR);
}

static bool
same(const struct hcsecd_result *r, const uint8_t addr[6], size_t *at)
{
	size_t i;

	for (i = 0; i < r->n; i++)
		if (memcmp(r->e[i].addr, addr, 6) == 0) {
			if (at != NULL)
				*at = i;
			return (true);
		}
	return (false);
}

/*
 * The entry FreeBSD's hcsecd.conf ships with a key, 00:11:22:33:44:55 and
 * 0x00112233445566778899aabbccddeeff (PROVENANCE K599): an example, not a
 * pairing.  Only that address with that key is taken for it.
 */
static bool
example(const struct hcsecd_entry *e)
{
	static const uint8_t addr[6] = { 0x55, 0x44, 0x33, 0x22, 0x11, 0x00 };
	static const uint8_t key[HCSECD_KEY_SIZE] = {
		0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
		0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff,
	};

	return (e->has_key && memcmp(e->addr, addr, 6) == 0 &&
	    memcmp(e->key, key, HCSECD_KEY_SIZE) == 0);
}

static bool
key_from(const char *s, size_t len, uint8_t key[HCSECD_KEY_SIZE])
{
	size_t i;

	if (len != 2 * HCSECD_KEY_SIZE)
		return (false);
	for (i = 0; i < len; i++)
		if (hexval(s[i]) < 0)
			return (false);
	for (i = 0; i < HCSECD_KEY_SIZE; i++)
		key[i] = (uint8_t)(hexval(s[2 * i]) << 4 | hexval(s[2 * i + 1]));
	return (true);
}

/* parser.y's grammar; false if the file does not parse. */
static bool
parse_conf(const char *conf, size_t clen, struct hcsecd_result *r)
{
	static const uint8_t none[6];
	struct lex x = { conf, conf + clen, NULL, 0 };
	struct hcsecd_entry e;
	enum tok t, v;
	bool bad_key;

	while ((t = next(&x)) != T_END) {
		if (t != T_DEVICE || next(&x) != T_OPEN)
			return (false);
		memset(&e, 0, sizeof(e));
		bad_key = false;
		t = next(&x);
		if (t == T_CLOSE)		/* options: at least one */
			return (false);
		while (t != T_CLOSE) {
			v = next(&x);
			switch (t) {
			case T_BDADDR:
				if (v != T_ADDRSTR)
					return (false);
				(void)addr_at(x.s, x.len, e.addr);
				break;
			case T_NAME:
				if (v != T_STR)
					return (false);
				e.name_len = x.len < HCSECD_NAME_MAX ? x.len :
				    HCSECD_NAME_MAX;
				memcpy(e.name, x.s, e.name_len);
				break;
			case T_KEY:
				if (v == T_NOKEY) {
					e.has_key = bad_key = false;
					break;
				}
				if (v != T_HEXSTR)
					return (false);
				e.has_key = key_from(x.s, x.len, e.key);
				bad_key = !e.has_key;
				break;
			case T_PIN:
				if (v == T_NOPIN)
					e.has_pin = false;
				else if (v == T_STR)
					e.has_pin = true;
				else
					return (false);
				break;
			default:
				return (false);
			}
			if (next(&x) != T_SEMI)
				return (false);
			t = next(&x);
		}
		if (memcmp(e.addr, none, 6) == 0)
			r->no_addr++;
		else if (example(&e))
			r->example++;
		else if (same(r, e.addr, NULL))
			r->dup++;		/* hcsecd keeps the first */
		else if (r->n == HCSECD_MAX)
			r->too_many++;
		else {
			if (bad_key)
				r->bad_key++;
			r->e[r->n++] = e;
		}
		explicit_bzero(&e, sizeof(e));
	}
	return (true);
}

/* Lines "xx:xx:xx:xx:xx:xx <32 hex digits>", as dump_keys_file() writes. */
static void
parse_keys(const char *keys, size_t klen, struct hcsecd_result *r)
{
	const char *p = keys, *end = keys + klen, *nl;
	uint8_t addr[6], key[HCSECD_KEY_SIZE];
	size_t len, at;

	for (; p < end; p = nl + 1) {
		if ((nl = memchr(p, '\n', (size_t)(end - p))) == NULL)
			nl = end;
		len = (size_t)(nl - p);
		if (len == 0 || p[0] == '#')
			continue;
		if (len != 17 + 1 + 2 * HCSECD_KEY_SIZE ||
		    !addr_at(p, len, addr) || p[17] != ' ' ||
		    !key_from(p + 18, len - 18, key)) {
			r->keys_bad++;
			continue;
		}
		if (!same(r, addr, &at)) {
			r->keys_unknown++;
			continue;
		}
		memcpy(r->e[at].key, key, sizeof(key));
		r->e[at].has_key = true;
	}
	explicit_bzero(key, sizeof(key));
}

void
hcsecd_parse(const char *conf, size_t clen, const char *keys, size_t klen,
    struct hcsecd_result *r)
{
	memset(r, 0, sizeof(*r));
	if (conf == NULL || clen == 0)
		clen = 0;
	else if (!parse_conf(conf, clen, r)) {
		explicit_bzero(r, sizeof(*r));
		r->conf_bad = true;
		return;
	}
	if (keys != NULL && klen > 0)
		parse_keys(keys, klen, r);
}
