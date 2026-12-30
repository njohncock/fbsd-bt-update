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
 * The device file format of docs/store.md, section 2.  Lines are written
 * in one fixed order; on reading, the first and last are fixed and the
 * others may come in any order, each at most once.
 */

#include <sys/stat.h>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "device_store.h"

#define	MAX_WORDS	16

struct word {
	const char	*p;
	size_t		 len;
};

static const char	hexdigits[] = "0123456789abcdef";

/* Letters, digits and -._ stand for themselves in a name (store.md). */
static int
name_plain(uint8_t c)
{

	return ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
	    (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_');
}

static int
word_char(char c)
{

	return ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-');
}

static int
all_zero(const uint8_t *p, size_t n)
{

	while (n-- > 0)
		if (*p++ != 0)
			return (0);
	return (1);
}

/* kind: one word of a-z, 0-9 and "-", or empty */
static int
valid_word(const char *s)
{

	for (; *s != '\0'; s++)
		if (!word_char(*s))
			return (0);
	return (1);
}

/* abilities: such words separated by single commas, or empty */
static int
valid_list(const char *s)
{
	int n = 0;

	if (*s == '\0')
		return (1);
	for (; *s != '\0'; s++) {
		if (*s == ',') {
			if (n == 0)
				return (0);
			n = 0;
		} else if (word_char(*s))
			n++;
		else
			return (0);
	}
	return (n > 0);
}

/*
 * A static random address has 0b11 in bits 47 and 46, and its other 46
 * bits are neither all 0 nor all 1 (Core, Vol 6 Part B, 1.3.2 and
 * 1.3.2.1).  Octet 5 is the most significant.
 */
static int
valid_static(const uint8_t a[DEVICE_STORE_ADDR_SIZE])
{
	uint8_t top = a[5] & 0x3f;
	int zero, ones, i;

	if ((a[5] & 0xc0) != 0xc0)
		return (0);
	zero = top == 0;
	ones = top == 0x3f;
	for (i = 0; i < 5; i++) {
		zero = zero && a[i] == 0x00;
		ones = ones && a[i] == 0xff;
	}
	return (!zero && !ones);
}

#define	INVALID(s) do {							\
	if (why != NULL)						\
		*why = (s);						\
	return (-1);							\
} while (0)

int
device_store_valid(const struct device_store_device *d, const char **why)
{
	int le, classic;

	if (d->addr_type == DEVICE_STORE_ADDR_RANDOM_STATIC) {
		if (!valid_static(d->addr))
			INVALID("not a static random address");
	} else if (d->addr_type != DEVICE_STORE_ADDR_PUBLIC)
		INVALID("address type");
	if (d->transport < DEVICE_STORE_LE || d->transport > DEVICE_STORE_BOTH)
		INVALID("transport");
	le = d->transport & DEVICE_STORE_LE;
	classic = d->transport & DEVICE_STORE_CLASSIC;
	/* A Classic address is public (K56). */
	if (classic && d->addr_type != DEVICE_STORE_ADDR_PUBLIC)
		INVALID("Classic with a random address");
	if (d->last != 0 && (d->transport != DEVICE_STORE_BOTH ||
	    (d->last != DEVICE_STORE_LE && d->last != DEVICE_STORE_CLASSIC)))
		INVALID("last transport");
	if (d->reconnect > 1)
		INVALID("reconnect");
	if (d->name_len > DEVICE_STORE_NAME_MAX ||
	    d->alias_len > DEVICE_STORE_NAME_MAX)
		INVALID("name too long");
	if (memchr(d->kind, '\0', sizeof(d->kind)) == NULL ||
	    !valid_word(d->kind))
		INVALID("kind");
	if (memchr(d->abilities, '\0', sizeof(d->abilities)) == NULL ||
	    !valid_list(d->abilities))
		INVALID("abilities");
	if (d->have_hid > 1)
		INVALID("hid");
	if (d->ltk.have > 1 || d->irk.have > 1 || d->link.have > 1)
		INVALID("key flag");
	if (d->ltk.have) {
		if (!le)
			INVALID("LE key without LE");
		if (d->ltk.size < 7 || d->ltk.size > 16)
			INVALID("key size");
		if (d->ltk.authenticated > 1 || d->ltk.sc > 1)
			INVALID("key strength");
		/* EDIV and Rand come only with pairing without SC. */
		if (d->ltk.sc &&
		    (d->ltk.ediv != 0 || !all_zero(d->ltk.rand, 8)))
			INVALID("EDIV or Rand with Secure Connections");
	}
	if (d->irk.have && !le)
		INVALID("LE key without LE");
	if (d->link.have) {
		if (!classic)
			INVALID("Classic key without Classic");
		if (d->link.authenticated > 1 || d->link.sc > 1)
			INVALID("key strength");
	}
	return (0);
}

/* --- Writing --- */

struct out {
	char	*p;
	size_t	 size, len;
	int	 full;
};

static void
put(struct out *o, const char *fmt, ...)
{
	va_list ap;
	int n;

	if (o->full)
		return;
	va_start(ap, fmt);
	n = vsnprintf(o->p + o->len, o->size - o->len, fmt, ap);
	va_end(ap);
	if (n < 0 || (size_t)n >= o->size - o->len)
		o->full = 1;
	else
		o->len += n;
}

static void
put_hex(struct out *o, const uint8_t *v, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++)
		put(o, "%c%c", hexdigits[v[i] >> 4], hexdigits[v[i] & 0xf]);
}

static void
put_name(struct out *o, const char *key, const uint8_t *v, size_t n)
{
	size_t i;

	if (n == 0)
		return;
	put(o, "%s ", key);
	for (i = 0; i < n; i++) {
		if (name_plain(v[i]))
			put(o, "%c", v[i]);
		else
			put(o, "%%%c%c", hexdigits[v[i] >> 4],
			    hexdigits[v[i] & 0xf]);
	}
	put(o, "\n");
}

static const char *
transport_name(int t)
{

	return (t == DEVICE_STORE_LE ? "le" :
	    t == DEVICE_STORE_CLASSIC ? "classic" : "both");
}

int
device_store_format(const struct device_store_device *d, char *buf,
    size_t size)
{
	struct out o = { buf, size, 0, 0 };

	if (device_store_valid(d, NULL) != 0) {
		errno = EINVAL;
		return (-1);
	}
	put(&o, "bluetooth-device %d\n", DEVICE_STORE_VERSION);
	put(&o, "address %02x:%02x:%02x:%02x:%02x:%02x %s\n", d->addr[5],
	    d->addr[4], d->addr[3], d->addr[2], d->addr[1], d->addr[0],
	    d->addr_type == DEVICE_STORE_ADDR_PUBLIC ? "public" :
	    "random-static");
	put(&o, "transport %s\n", transport_name(d->transport));
	if (d->last != 0)
		put(&o, "last %s\n", transport_name(d->last));
	put_name(&o, "name", d->name, d->name_len);
	put_name(&o, "alias", d->alias, d->alias_len);
	if (d->kind[0] != '\0')
		put(&o, "kind %s\n", d->kind);
	if (d->abilities[0] != '\0')
		put(&o, "abilities %s\n", d->abilities);
	put(&o, "reconnect %s\n", d->reconnect ? "yes" : "no");
	if (d->have_hid)
		put(&o, "hid %04x %04x %04x\n", d->hid_vendor, d->hid_product,
		    d->hid_version);
	if (d->ltk.have) {
		put(&o, "key ltk ");
		put_hex(&o, d->ltk.key, sizeof(d->ltk.key));
		put(&o, " size %u authenticated %s sc %s", d->ltk.size,
		    d->ltk.authenticated ? "yes" : "no",
		    d->ltk.sc ? "yes" : "no");
		if (!d->ltk.sc) {
			put(&o, " ediv %04x rand ", d->ltk.ediv);
			put_hex(&o, d->ltk.rand, sizeof(d->ltk.rand));
		}
		put(&o, "\n");
	}
	if (d->irk.have) {
		put(&o, "key irk ");
		put_hex(&o, d->irk.key, sizeof(d->irk.key));
		put(&o, "\n");
	}
	if (d->link.have) {
		put(&o, "key link ");
		put_hex(&o, d->link.key, sizeof(d->link.key));
		put(&o, " authenticated %s sc %s\n",
		    d->link.authenticated ? "yes" : "no",
		    d->link.sc ? "yes" : "no");
	}
	put(&o, "end\n");
	if (o.full) {
		errno = ENOSPC;
		return (-1);
	}
	return ((int)o.len);
}

/* --- Reading --- */

static int
is(const struct word *w, const char *s)
{

	return (w->len == strlen(s) && memcmp(w->p, s, w->len) == 0);
}

static int
hexval(char c)
{

	if (c >= '0' && c <= '9')
		return (c - '0');
	if (c >= 'a' && c <= 'f')
		return (c - 'a' + 10);
	return (-1);		/* upper case is not what we write */
}

/* Exactly 2n lower-case hex digits */
static int
get_hex(const struct word *w, uint8_t *v, size_t n)
{
	size_t i;
	int hi, lo;

	if (w->len != 2 * n)
		return (-1);
	for (i = 0; i < n; i++) {
		if ((hi = hexval(w->p[2 * i])) < 0 ||
		    (lo = hexval(w->p[2 * i + 1])) < 0)
			return (-1);
		v[i] = (uint8_t)(hi << 4 | lo);
	}
	return (0);
}

static int
get_u16(const struct word *w, uint16_t *v)
{
	uint8_t b[2];

	if (get_hex(w, b, 2) != 0)
		return (-1);
	*v = (uint16_t)(b[0] << 8 | b[1]);
	return (0);
}

static int
get_bool(const struct word *w, uint8_t *v)
{

	if (is(w, "yes"))
		*v = 1;
	else if (is(w, "no"))
		*v = 0;
	else
		return (-1);
	return (0);
}

static int
get_transport(const struct word *w, uint8_t *v, int both)
{

	if (is(w, "le"))
		*v = DEVICE_STORE_LE;
	else if (is(w, "classic"))
		*v = DEVICE_STORE_CLASSIC;
	else if (both && is(w, "both"))
		*v = DEVICE_STORE_BOTH;
	else
		return (-1);
	return (0);
}

/* A name as written by put_name(): nothing else reads back. */
static int
get_name(const struct word *w, uint8_t *v, size_t *n)
{
	size_t i;
	int hi, lo;
	uint8_t c;

	*n = 0;
	for (i = 0; i < w->len; i++) {
		if (*n == DEVICE_STORE_NAME_MAX)
			return (-1);
		c = (uint8_t)w->p[i];
		if (c == '%') {
			if (i + 2 >= w->len)
				return (-1);
			if ((hi = hexval(w->p[i + 1])) < 0 ||
			    (lo = hexval(w->p[i + 2])) < 0)
				return (-1);
			c = (uint8_t)(hi << 4 | lo);
			if (name_plain(c))
				return (-1);	/* would be written plain */
			i += 2;
		} else if (!name_plain(c))
			return (-1);
		v[(*n)++] = c;
	}
	return (*n > 0 ? 0 : -1);
}

static int
get_text(const struct word *w, char *v, size_t size)
{

	if (w->len == 0 || w->len >= size)
		return (-1);
	memcpy(v, w->p, w->len);
	v[w->len] = '\0';
	return (0);
}

/*
 * Split a line into words at single spaces.  Only printable ASCII is
 * allowed; no empty word, so no leading, trailing or double space.
 */
static int
split(const char *p, size_t len, struct word *w, int *nw)
{
	size_t i, start = 0;

	*nw = 0;
	for (i = 0; i <= len; i++) {
		if (i < len && p[i] != ' ') {
			if (p[i] < 0x21 || p[i] > 0x7e)
				return (-1);
			continue;
		}
		if (i == start || *nw == MAX_WORDS)
			return (-1);
		w[*nw].p = p + start;
		w[*nw].len = i - start;
		(*nw)++;
		start = i + 1;
	}
	return (0);
}

enum {
	SEEN_ADDRESS = 0x0001, SEEN_TRANSPORT = 0x0002, SEEN_LAST = 0x0004,
	SEEN_NAME = 0x0008, SEEN_ALIAS = 0x0010, SEEN_KIND = 0x0020,
	SEEN_ABILITIES = 0x0040, SEEN_RECONNECT = 0x0080, SEEN_HID = 0x0100,
	SEEN_LTK = 0x0200, SEEN_IRK = 0x0400, SEEN_LINK = 0x0800,
};

#define	REQUIRED	(SEEN_ADDRESS | SEEN_TRANSPORT | SEEN_RECONNECT)

/* One line after the first; returns its SEEN_ bit, or -1. */
static int
parse_line(const struct word *w, int nw, struct device_store_device *d)
{
	uint8_t a[DEVICE_STORE_ADDR_SIZE];
	unsigned size;
	int i;

	if (is(&w[0], "address") && nw == 3) {
		/* xx:xx:xx:xx:xx:xx, most significant first */
		if (w[1].len != 17)
			return (-1);
		for (i = 0; i < 6; i++) {
			struct word b = { w[1].p + 3 * i, 2 };

			if ((i < 5 && w[1].p[3 * i + 2] != ':') ||
			    get_hex(&b, &a[5 - i], 1) != 0)
				return (-1);
		}
		memcpy(d->addr, a, sizeof(a));
		if (is(&w[2], "public"))
			d->addr_type = DEVICE_STORE_ADDR_PUBLIC;
		else if (is(&w[2], "random-static"))
			d->addr_type = DEVICE_STORE_ADDR_RANDOM_STATIC;
		else
			return (-1);
		return (SEEN_ADDRESS);
	}
	if (is(&w[0], "transport") && nw == 2)
		return (get_transport(&w[1], &d->transport, 1) == 0 ?
		    SEEN_TRANSPORT : -1);
	if (is(&w[0], "last") && nw == 2)
		return (get_transport(&w[1], &d->last, 0) == 0 ?
		    SEEN_LAST : -1);
	if (is(&w[0], "name") && nw == 2)
		return (get_name(&w[1], d->name, &d->name_len) == 0 ?
		    SEEN_NAME : -1);
	if (is(&w[0], "alias") && nw == 2)
		return (get_name(&w[1], d->alias, &d->alias_len) == 0 ?
		    SEEN_ALIAS : -1);
	if (is(&w[0], "kind") && nw == 2)
		return (get_text(&w[1], d->kind, sizeof(d->kind)) == 0 ?
		    SEEN_KIND : -1);
	if (is(&w[0], "abilities") && nw == 2)
		return (get_text(&w[1], d->abilities, sizeof(d->abilities)) ==
		    0 ? SEEN_ABILITIES : -1);
	if (is(&w[0], "reconnect") && nw == 2)
		return (get_bool(&w[1], &d->reconnect) == 0 ?
		    SEEN_RECONNECT : -1);
	if (is(&w[0], "hid") && nw == 4) {
		if (get_u16(&w[1], &d->hid_vendor) != 0 ||
		    get_u16(&w[2], &d->hid_product) != 0 ||
		    get_u16(&w[3], &d->hid_version) != 0)
			return (-1);
		d->have_hid = 1;
		return (SEEN_HID);
	}
	if (!is(&w[0], "key") || nw < 3)
		return (-1);
	if (is(&w[1], "ltk") && (nw == 9 || nw == 13)) {
		if (get_hex(&w[2], d->ltk.key, sizeof(d->ltk.key)) != 0 ||
		    !is(&w[3], "size") || w[4].len > 2 ||
		    !is(&w[5], "authenticated") ||
		    get_bool(&w[6], &d->ltk.authenticated) != 0 ||
		    !is(&w[7], "sc") || get_bool(&w[8], &d->ltk.sc) != 0)
			return (-1);
		/* Decimal, as written: 7 to 16, no leading zero */
		if (w[4].p[0] < '1' || w[4].p[0] > '9' ||
		    (w[4].len == 2 && (w[4].p[1] < '0' || w[4].p[1] > '9')))
			return (-1);
		size = w[4].p[0] - '0';
		if (w[4].len == 2)
			size = size * 10 + (w[4].p[1] - '0');
		d->ltk.size = (uint8_t)size;
		/* EDIV and Rand are written exactly when SC is not used. */
		if ((nw == 13) == (d->ltk.sc != 0))
			return (-1);
		if (nw == 13 && (!is(&w[9], "ediv") ||
		    get_u16(&w[10], &d->ltk.ediv) != 0 ||
		    !is(&w[11], "rand") ||
		    get_hex(&w[12], d->ltk.rand, sizeof(d->ltk.rand)) != 0))
			return (-1);
		d->ltk.have = 1;
		return (SEEN_LTK);
	}
	if (is(&w[1], "irk") && nw == 3) {
		if (get_hex(&w[2], d->irk.key, sizeof(d->irk.key)) != 0)
			return (-1);
		d->irk.have = 1;
		return (SEEN_IRK);
	}
	if (is(&w[1], "link") && nw == 7) {
		if (get_hex(&w[2], d->link.key, sizeof(d->link.key)) != 0 ||
		    !is(&w[3], "authenticated") ||
		    get_bool(&w[4], &d->link.authenticated) != 0 ||
		    !is(&w[5], "sc") || get_bool(&w[6], &d->link.sc) != 0)
			return (-1);
		d->link.have = 1;
		return (SEEN_LINK);
	}
	return (-1);		/* key csrk among them: reserved */
}

/*
 * A first line, "<word> N", N decimal without a leading zero: 0 for
 * version 0, 1 for a newer one, -1 for anything else.
 */
static int
header(const struct word *w, int nw, const char *word)
{
	size_t i;

	if (nw != 2 || !is(&w[0], word) || w[1].len > 9 ||
	    (w[1].len > 1 && w[1].p[0] == '0'))
		return (-1);
	for (i = 0; i < w[1].len; i++)
		if (w[1].p[i] < '0' || w[1].p[i] > '9')
			return (-1);
	return (is(&w[1], "0") ? 0 : 1);
}

#define	DAMAGED(s) do {							\
	if (why != NULL)						\
		*why = (s);						\
	return (DEVICE_STORE_DAMAGED);					\
} while (0)

int
device_store_parse(const char *buf, size_t len,
    struct device_store_device *d, const char **why)
{
	struct device_store_device n;
	struct word w[MAX_WORDS];
	const char *p, *nl, *end = buf + len;
	int nw, bit, r, seen = 0, line = 0;

	if (len > DEVICE_STORE_FILE_MAX)
		DAMAGED("too long");
	memset(&n, 0, sizeof(n));
	for (p = buf; p < end; p = nl + 1, line++) {
		if ((nl = memchr(p, '\n', end - p)) == NULL)
			DAMAGED("cut off");
		if (split(p, nl - p, w, &nw) != 0)
			DAMAGED("bad characters or spacing");
		if (line == 0) {
			if ((r = header(w, nw, "bluetooth-device")) < 0)
				DAMAGED("not a device file");
			if (r > 0) {
				if (why != NULL)
					*why = "newer format version";
				return (DEVICE_STORE_NEWER);
			}
			continue;
		}
		if (nw == 1 && is(&w[0], "end")) {
			if (nl + 1 != end)
				DAMAGED("data after end");
			if ((seen & REQUIRED) != REQUIRED)
				DAMAGED("a required line is missing");
			if (device_store_valid(&n, why) != 0)
				return (DEVICE_STORE_DAMAGED);
			memcpy(n.id, d->id, sizeof(n.id));
			*d = n;
			return (0);
		}
		if ((bit = parse_line(w, nw, &n)) < 0)
			DAMAGED("unknown or malformed line");
		if (seen & bit)
			DAMAGED("repeated line");
		seen |= bit;
	}
	DAMAGED("cut off");
}

/* --- Files --- */

#ifdef DEVICE_STORE_TESTING
void	(*device_store_step)(int step);
#define	STEP(n) do {							\
	if (device_store_step != NULL)					\
		device_store_step(n);					\
} while (0)
#else
#define	STEP(n)	do { } while (0)
#endif

void
device_store_new_id(uint8_t id[DEVICE_STORE_ID_SIZE])
{

	arc4random_buf(id, DEVICE_STORE_ID_SIZE);
}

void
device_store_file(const uint8_t id[DEVICE_STORE_ID_SIZE], const char *suffix,
    char name[DEVICE_STORE_NAME_SIZE])
{
	int i;

	for (i = 0; i < DEVICE_STORE_ID_SIZE; i++) {
		name[2 * i] = hexdigits[id[i] >> 4];
		name[2 * i + 1] = hexdigits[id[i] & 0xf];
	}
	strlcpy(name + 2 * DEVICE_STORE_ID_SIZE, suffix,
	    DEVICE_STORE_NAME_SIZE - 2 * DEVICE_STORE_ID_SIZE);
}

static int
write_all(int fd, const char *p, size_t n)
{
	ssize_t w;

	while (n > 0) {
		if ((w = write(fd, p, n)) < 0) {
			if (errno == EINTR)
				continue;
			return (-1);
		}
		p += w;
		n -= w;
	}
	return (0);
}

/*
 * store.md, section 3: write a temporary file, flush it, rename it over
 * the old one, flush the directory.  rename(2) keeps the old or the new
 * file under the name across a crash (K55).
 */
static int
save_text(int dirfd, const char *tmp, const char *name, const char *text,
    int len)
{
	int fd, saved;

	fd = openat(dirfd, tmp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW |
	    O_CLOEXEC, 0600);
	if (fd < 0)
		return (-1);
	STEP(1);
	if (write_all(fd, text, len / 2) != 0)
		goto fail;
	STEP(2);
	if (write_all(fd, text + len / 2, len - len / 2) != 0)
		goto fail;
	STEP(3);
	/* Otherwise a power cut can leave the new name on an empty file. */
	if (fsync(fd) != 0)
		goto fail;
	STEP(4);
	if (close(fd) != 0) {
		fd = -1;
		goto fail;
	}
	fd = -1;
	if (renameat(dirfd, tmp, dirfd, name) != 0)
		goto fail;
	STEP(5);
	if (fsync(dirfd) != 0) {
		errno = EIO;
		return (-1);
	}
	STEP(6);
	return (0);
fail:
	saved = errno;
	if (fd >= 0)
		close(fd);
	unlinkat(dirfd, tmp, 0);
	errno = saved;
	return (-1);
}

int
device_store_save(int dirfd, const struct device_store_device *d)
{
	char text[DEVICE_STORE_FILE_MAX], tmp[DEVICE_STORE_NAME_SIZE];
	char name[DEVICE_STORE_NAME_SIZE];
	int len;

	if ((len = device_store_format(d, text, sizeof(text))) < 0)
		return (-1);
	device_store_file(d->id, ".device.tmp", tmp);
	device_store_file(d->id, ".device", name);
	return (save_text(dirfd, tmp, name, text, len));
}

/*
 * The cache and the SDP record go first: a stop in between leaves a
 * device without them, which may be deleted at any time (store.md,
 * section 1), never them without their device.
 */
int
device_store_forget(int dirfd, const uint8_t id[DEVICE_STORE_ID_SIZE])
{
	static const char *const suffixes[] = {
		".cache.tmp", ".cache", ".sdp.tmp", ".sdp", ".device.tmp",
		".device"
	};
	char name[DEVICE_STORE_NAME_SIZE];
	size_t i;

	for (i = 0; i < sizeof(suffixes) / sizeof(suffixes[0]); i++) {
		device_store_file(id, suffixes[i], name);
		if (unlinkat(dirfd, name, 0) != 0 && errno != ENOENT)
			return (-1);
	}
	return (fsync(dirfd));
}

/*
 * --- The GATT cache (store.md section 5, task F4b) and the SDP record
 * (section 5, task G7b): bytes from an engine, saved and read alike ---
 */

static int
blob_save(int dirfd, const uint8_t id[DEVICE_STORE_ID_SIZE],
    const char *suffix, const char *tmp_suffix, const uint8_t *blob,
    size_t len, size_t max)
{
	char tmp[DEVICE_STORE_NAME_SIZE], name[DEVICE_STORE_NAME_SIZE];

	if (len == 0 || len > max) {
		errno = EINVAL;
		return (-1);
	}
	device_store_file(id, tmp_suffix, tmp);
	device_store_file(id, suffix, name);
	return (save_text(dirfd, tmp, name, (const char *)blob, (int)len));
}

static int
blob_delete(int dirfd, const uint8_t id[DEVICE_STORE_ID_SIZE],
    const char *suffix)
{
	char name[DEVICE_STORE_NAME_SIZE];

	device_store_file(id, suffix, name);
	if (unlinkat(dirfd, name, 0) != 0)
		return (errno == ENOENT ? 0 : -1);
	return (0);
}

int
device_store_cache_save(int dirfd, const uint8_t id[DEVICE_STORE_ID_SIZE],
    const uint8_t *cache, size_t len)
{

	return (blob_save(dirfd, id, ".cache", ".cache.tmp", cache, len,
	    DEVICE_STORE_CACHE_MAX));
}

int
device_store_cache_delete(int dirfd, const uint8_t id[DEVICE_STORE_ID_SIZE])
{

	return (blob_delete(dirfd, id, ".cache"));
}

int
device_store_sdp_save(int dirfd, const uint8_t id[DEVICE_STORE_ID_SIZE],
    const uint8_t *sdp, size_t len)
{

	return (blob_save(dirfd, id, ".sdp", ".sdp.tmp", sdp, len,
	    DEVICE_STORE_SDP_MAX));
}

int
device_store_sdp_delete(int dirfd, const uint8_t id[DEVICE_STORE_ID_SIZE])
{

	return (blob_delete(dirfd, id, ".sdp"));
}

/* --- Reading a directory --- */

struct loaded {
	char				name[DEVICE_STORE_NAME_SIZE];
	struct timespec			mtime;
	int				used;
	struct device_store_device	d;
};

/* "<32 lower-case hex digits><suffix>", and the ID it names */
static int
our_name(const char *name, const char *suffix,
    uint8_t id[DEVICE_STORE_ID_SIZE])
{
	struct word w = { name, 2 * DEVICE_STORE_ID_SIZE };

	if (strlen(name) != w.len + strlen(suffix) ||
	    strcmp(name + w.len, suffix) != 0)
		return (0);
	return (get_hex(&w, id, DEVICE_STORE_ID_SIZE) == 0);
}

static int
by_name(const void *a, const void *b)
{

	return (strcmp(*(char *const *)a, *(char *const *)b));
}

static int
newer(const struct loaded *a, const struct loaded *b)
{

	if (a->mtime.tv_sec != b->mtime.tv_sec)
		return (a->mtime.tv_sec > b->mtime.tv_sec);
	if (a->mtime.tv_nsec != b->mtime.tv_nsec)
		return (a->mtime.tv_nsec > b->mtime.tv_nsec);
	/* The same time: the first name, so the choice never varies */
	return (strcmp(a->name, b->name) < 0);
}

#define	LOG(name, what) do {						\
	if (log != NULL)						\
		log(arg, (name), (what));				\
} while (0)

/*
 * One "<id>.device" file into *l: 0 if usable, else -1 after dealing
 * with it as store.md section 4 says.
 */
/*
 * Read one of our files, as store.md section 4 says: a regular file,
 * not a link, owned by uid and closed to others.  Its length, or -1
 * after logging why it is not used; a missing file is -1 with errno
 * ENOENT, not logged.
 */
static ssize_t
read_ours(int dirfd, uid_t uid, const char *name, char *buf, size_t size,
    struct stat *stp, device_store_log_cb *log, void *arg)
{
	struct stat st;
	ssize_t n;
	int fd;

	/* No links; no waiting on a FIFO left in the directory */
	fd = openat(dirfd, name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK |
	    O_CLOEXEC);
	if (fd < 0) {
		if (errno == ENOENT)
			return (-1);
		LOG(name, errno == ELOOP || errno == EMLINK ?
		    "a link, not used" : "cannot be opened, not used");
		return (-1);
	}
	if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
		close(fd);
		LOG(name, "not a regular file, not used");
		return (-1);
	}
	if (st.st_uid != uid || (st.st_mode & 077) != 0) {
		close(fd);
		LOG(name, "wrong owner or open to others, not used");
		return (-1);
	}
	n = read(fd, buf, size);
	close(fd);
	if (n < 0) {
		LOG(name, "cannot be read, not used");
		return (-1);
	}
	*stp = st;
	return (n);
}

/* A damaged file is kept aside under "<name>.damaged" (section 4). */
static void
put_aside(int dirfd, const char *name, const char *why,
    device_store_log_cb *log, void *arg)
{
	char damaged[DEVICE_STORE_NAME_SIZE + 8];

	snprintf(damaged, sizeof(damaged), "%s.damaged", name);
	if (renameat(dirfd, name, dirfd, damaged) == 0)
		LOG(name, why != NULL ? why : "damaged");
	else
		LOG(name, "damaged, and could not be renamed");
}

static int
load_one(int dirfd, uid_t uid, const char *name, struct loaded *l,
    device_store_log_cb *log, void *arg)
{
	char buf[DEVICE_STORE_FILE_MAX + 1];
	struct stat st;
	const char *why = NULL;
	ssize_t n;
	int r;

	memset(l, 0, sizeof(*l));
	if ((n = read_ours(dirfd, uid, name, buf, sizeof(buf), &st, log,
	    arg)) < 0)
		return (-1);
	our_name(name, ".device", l->d.id);
	r = device_store_parse(buf, n, &l->d, &why);
	if (r == DEVICE_STORE_NEWER) {
		/* Going back to an older bluetoothd must not lose it. */
		LOG(name, "a newer format version, left alone");
		return (-1);
	}
	if (r != 0) {
		put_aside(dirfd, name, why, log, arg);
		return (-1);
	}
	strlcpy(l->name, name, sizeof(l->name));
	l->mtime = st.st_mtim;
	return (0);
}

int
device_store_load(int dirfd, uid_t uid, device_store_found_cb *found,
    device_store_log_cb *log, void *arg)
{
	uint8_t id[DEVICE_STORE_ID_SIZE];
	struct loaded *l = NULL, *a, *b;
	struct dirent *e;
	char **names = NULL, **more;
	size_t nnames = 0, cap = 0, i, j;
	int fd, nl = 0, count = 0, saved;
	DIR *dir;

	if ((fd = dup(dirfd)) < 0)
		return (-1);
	if ((dir = fdopendir(fd)) == NULL) {
		saved = errno;
		close(fd);
		errno = saved;
		return (-1);
	}
	rewinddir(dir);
	while ((e = readdir(dir)) != NULL) {
		if (our_name(e->d_name, ".device.tmp", id) ||
		    our_name(e->d_name, ".cache.tmp", id) ||
		    our_name(e->d_name, ".sdp.tmp", id)) {
			/* Never finished (section 3), so never confirmed */
			if (unlinkat(dirfd, e->d_name, 0) == 0)
				LOG(e->d_name, "unfinished, deleted");
			continue;
		}
		/* Other names, the cache, .sdp and .damaged among them, stay. */
		if (!our_name(e->d_name, ".device", id))
			continue;
		if (nnames == cap) {
			cap = cap == 0 ? 16 : 2 * cap;
			if ((more = reallocarray(names, cap,
			    sizeof(*names))) == NULL)
				goto fail;
			names = more;
		}
		if ((names[nnames] = strdup(e->d_name)) == NULL)
			goto fail;
		nnames++;
	}
	closedir(dir);
	dir = NULL;
	if (nnames > 0)
		qsort(names, nnames, sizeof(*names), by_name);
	if ((l = calloc(DEVICE_STORE_DEVICES_MAX, sizeof(*l))) == NULL)
		goto fail;

	for (i = 0; i < nnames; i++) {
		if (nl == DEVICE_STORE_DEVICES_MAX) {
			LOG(names[i], "more devices than allowed, not used");
			continue;
		}
		if (load_one(dirfd, uid, names[i], &l[nl], log, arg) == 0)
			l[nl++].used = 1;
	}

	/* Two files with one address: both stay, the newer is used. */
	for (i = 0; i < (size_t)nl; i++) {
		for (j = i + 1; j < (size_t)nl; j++) {
			a = &l[i];
			b = &l[j];
			if (!a->used || !b->used ||
			    a->d.addr_type != b->d.addr_type ||
			    memcmp(a->d.addr, b->d.addr,
			    sizeof(a->d.addr)) != 0)
				continue;
			if (newer(a, b)) {
				b->used = 0;
				LOG(b->name, "same address as a newer file, "
				    "not used");
			} else {
				a->used = 0;
				LOG(a->name, "same address as a newer file, "
				    "not used");
			}
		}
	}

	for (i = 0; i < (size_t)nl; i++) {
		if (!l[i].used)
			continue;
		count++;
		if (found != NULL)
			found(arg, &l[i].d);
	}
	for (i = 0; i < nnames; i++)
		free(names[i]);
	free(names);
	free(l);
	return (count);
fail:
	saved = errno;
	if (dir != NULL)
		closedir(dir);
	for (i = 0; i < nnames; i++)
		free(names[i]);
	free(names);
	free(l);
	errno = saved;
	return (-1);
}

/* --- The adapter's file (D123) --- */

int
device_store_adapter_format(const struct device_store_adapter *a, char *buf,
    size_t size)
{
	struct out o = { buf, size, 0, 0 };

	if (a->name_len > DEVICE_STORE_NAME_MAX) {
		errno = EINVAL;
		return (-1);
	}
	/* Version 1 only with what version 0 does not know (D165). */
	put(&o, "bluetooth-adapter %d\n", a->ssp_off ? 1 : 0);
	put_name(&o, "name", a->name, a->name_len);
	if (a->ssp_off)
		put(&o, "ssp off\n");
	put(&o, "end\n");
	if (o.full) {
		errno = ENOSPC;
		return (-1);
	}
	return ((int)o.len);
}

int
device_store_adapter_parse(const char *buf, size_t len,
    struct device_store_adapter *a, const char **why)
{
	struct device_store_adapter n;
	struct word w[MAX_WORDS];
	const char *p, *nl, *end = buf + len;
	int nw, r, seen = 0, line = 0, version = 0;

	if (len > DEVICE_STORE_FILE_MAX)
		DAMAGED("too long");
	memset(&n, 0, sizeof(n));
	for (p = buf; p < end; p = nl + 1, line++) {
		if ((nl = memchr(p, '\n', end - p)) == NULL)
			DAMAGED("cut off");
		if (split(p, nl - p, w, &nw) != 0)
			DAMAGED("bad characters or spacing");
		if (line == 0) {
			if ((r = header(w, nw, "bluetooth-adapter")) < 0)
				DAMAGED("not an adapter file");
			/* Version 1 adds `ssp off` (G2b2b, D165). */
			if (r > 0 && is(&w[1], "1"))
				version = 1;
			else if (r > 0) {
				if (why != NULL)
					*why = "newer format version";
				return (DEVICE_STORE_NEWER);
			}
			continue;
		}
		if (nw == 1 && is(&w[0], "end")) {
			if (nl + 1 != end)
				DAMAGED("data after end");
			*a = n;
			return (0);
		}
		if (version == 1 && nw == 2 && is(&w[0], "ssp") &&
		    is(&w[1], "off")) {
			if (n.ssp_off)
				DAMAGED("repeated line");
			n.ssp_off = 1;
			continue;
		}
		if (nw != 2 || !is(&w[0], "name") ||
		    get_name(&w[1], n.name, &n.name_len) != 0)
			DAMAGED("unknown or malformed line");
		if (seen)
			DAMAGED("repeated line");
		seen = 1;
	}
	DAMAGED("cut off");
}

int
device_store_adapter_save(int dirfd, const struct device_store_adapter *a)
{
	char text[DEVICE_STORE_FILE_MAX];
	int len;

	if ((len = device_store_adapter_format(a, text, sizeof(text))) < 0)
		return (-1);
	return (save_text(dirfd, DEVICE_STORE_ADAPTER_FILE ".tmp",
	    DEVICE_STORE_ADAPTER_FILE, text, len));
}

int
device_store_adapter_load(int dirfd, uid_t uid, struct device_store_adapter *a,
    device_store_log_cb *log, void *arg)
{
	char buf[DEVICE_STORE_FILE_MAX + 1];
	struct stat st;
	const char *why = NULL;
	ssize_t n;
	int r;

	memset(a, 0, sizeof(*a));
	/* Never finished (section 3), so never confirmed */
	if (unlinkat(dirfd, DEVICE_STORE_ADAPTER_FILE ".tmp", 0) == 0)
		LOG(DEVICE_STORE_ADAPTER_FILE ".tmp", "unfinished, deleted");
	/* None, or one not used: nothing set. */
	if ((n = read_ours(dirfd, uid, DEVICE_STORE_ADAPTER_FILE, buf,
	    sizeof(buf), &st, log, arg)) < 0)
		return (0);
	r = device_store_adapter_parse(buf, n, a, &why);
	if (r == DEVICE_STORE_NEWER) {
		LOG(DEVICE_STORE_ADAPTER_FILE, "a newer format version, "
		    "left alone");
		return (DEVICE_STORE_NEWER);
	}
	if (r != 0)
		put_aside(dirfd, DEVICE_STORE_ADAPTER_FILE, why, log, arg);
	return (0);
}

/* read_ours() leaves errno as it was when it logs: whether it did. */
struct cache_log {
	device_store_log_cb	*log;
	void			*arg;
	int			 logged;
};

static void
cache_log(void *arg, const char *file, const char *what)
{
	struct cache_log *c = arg;

	c->logged = 1;
	if (c->log != NULL)
		c->log(c->arg, file, what);
}

static ssize_t
blob_load(int dirfd, uid_t uid, const uint8_t id[DEVICE_STORE_ID_SIZE],
    const char *suffix, uint8_t *buf, size_t size, device_store_log_cb *log,
    void *arg)
{
	struct cache_log c = { log, arg, 0 };
	char name[DEVICE_STORE_NAME_SIZE];
	struct stat st;
	ssize_t n;

	device_store_file(id, suffix, name);
	if ((n = read_ours(dirfd, uid, name, (char *)buf, size, &st,
	    cache_log, &c)) < 0) {
		errno = c.logged ? EPERM : ENOENT;
		return (-1);
	}
	/* store.md section 4: a damaged cache is deleted */
	if (n == 0 || st.st_size > (off_t)size || st.st_size != n) {
		if (unlinkat(dirfd, name, 0) == 0)
			LOG(name, "damaged, deleted");
		errno = EFBIG;
		return (-1);
	}
	return (n);
}

ssize_t
device_store_cache_load(int dirfd, uid_t uid,
    const uint8_t id[DEVICE_STORE_ID_SIZE], uint8_t *buf, size_t size,
    device_store_log_cb *log, void *arg)
{

	return (blob_load(dirfd, uid, id, ".cache", buf, size, log, arg));
}

ssize_t
device_store_sdp_load(int dirfd, uid_t uid,
    const uint8_t id[DEVICE_STORE_ID_SIZE], uint8_t *buf, size_t size,
    device_store_log_cb *log, void *arg)
{

	return (blob_load(dirfd, uid, id, ".sdp", buf, size, log, arg));
}
