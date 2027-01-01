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
 * A libFuzzer target for a whole store folder on disk (task H2h, D563):
 * device_store.c's loads run over a folder that the input lays out in a
 * work folder, the environment's FUZZ_WORK, emptied after each input,
 * and are checked against docs/store.md section 4.
 *
 * Input: an octet of flags, then up to 16 records of four octets k, i,
 * c, m, each a file in the folder, left out if its name is taken.  ID
 * i modulo 4 is one of four fixed IDs; the name, by k modulo 12:
 *   0 "<id>.device"   1 "<id>.device.tmp"   2 "<id>.cache.tmp"
 *   3 "<id>.sdp.tmp"  4 "<id>.device.damaged"   5 "<id>.cache"
 *   6 "<id>.sdp"      7 "adapter"           8 "adapter.tmp"
 *   9 a junk name: an octet, its length modulo 12 plus 1, then octets
 *  10 a folder, "<id>.device" (m bit 7: "<id>.device.tmp")
 *  11 a link to a valid device file outside the folder, named as 10
 * A file's contents, by c modulo 4: 0 from the input, a length of two
 * octets (modulo 5000) then the octets; for a cache or SDP file with c
 * bit 2 set, zeros one more than its limit instead; 1 a valid file
 * (next octet t: t modulo 3 one of three devices, (t / 4) modulo 4 one
 * of four addresses; for "adapter" and "adapter.tmp", no t: an adapter
 * file) with one line, the next octet modulo the number of lines,
 * replaced by a length octet (modulo 64) and octets; 2 that valid file
 * unchanged; 3 empty.  m bit 0 opens the file to the group; bits 1 and
 * 2 are its time, in seconds, so that two files with one address may
 * have the same time.
 *
 * Flags bit 0: the folder is read first as another user.  Then as its
 * owner, twice.  Each load: device_store_adapter_load(),
 * device_store_load(), then device_store_cache_load() and
 * device_store_sdp_load() for each of the four IDs.
 *
 * abort() (a finding) if a load does other than section 4 says, worked
 * out here from the folder before it: the devices found are not exactly
 * the usable "<id>.device" files (ours, closed to others, valid), in
 * name order, with the newer of two with one address, each the device
 * its file holds with its file's ID; the count returned differs; a
 * temporary file (not a folder) is left; a damaged device or adapter
 * file, of ours, is not renamed ".damaged"; a cache or SDP file of ours
 * that is empty or too long is not deleted, or one that is not is not
 * read whole; anything else in the folder changes, or anything at all
 * but temporary files when read as another user; the adapter's result
 * is not its file's; the file outside changes; the second load as owner
 * finds or changes anything different; or an allocation or descriptor
 * is left after the input.
 */

#include <sys/param.h>
#include <sys/stat.h>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "device_store.h"
#include "fuzz_adapter.h"

int	LLVMFuzzerTestOneInput(const uint8_t *, size_t);
int	LLVMFuzzerInitialize(int *argc, char ***argv);

#define	NIDS		4
#define	NREC		16
#define	NENT		64
#define	NTPL		3
#define	NADDR		4
#define	TEXT_MAX	(DEVICE_STORE_FILE_MAX + 1)
#define	BIG		(DEVICE_STORE_CACHE_MAX + 1)

enum { T_REG, T_DIR, T_LNK };

struct ent {
	char		name[64];
	int		type;
	mode_t		mode;
	uid_t		uid;
	off_t		size;
	uint64_t	hash;
	struct timespec	mtime;
};

struct snap {
	struct ent	e[NENT];
	int		n;
};

struct found {
	struct device_store_device	d[NREC];
	int				n;
};

static char work[PATH_MAX], store[PATH_MAX], outside[PATH_MAX];
static int dfd = -1;
static uint8_t ids[NIDS][DEVICE_STORE_ID_SIZE];
static char tpl[NTPL][NADDR][TEXT_MAX];
static char adapter_tpl[TEXT_MAX];
static uint8_t filebuf[BIG + 1];

/* FNV-1a, 64 bits */
static uint64_t
fnv(const uint8_t *p, size_t n)
{
	uint64_t h = 14695981039346656037ULL;

	while (n-- > 0)
		h = (h ^ *p++) * 1099511628211ULL;
	return (h);
}

/* A regular file's contents, up to max octets: the number read. */
static ssize_t
slurp(const char *name, uint8_t *buf, size_t max)
{
	ssize_t n, got = 0;
	int fd;

	if ((fd = openat(dfd, name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK |
	    O_CLOEXEC)) < 0)
		abort();
	while ((size_t)got < max &&
	    (n = read(fd, buf + got, max - got)) > 0)
		got += n;
	close(fd);
	return (got);
}

static int
by_ent(const void *a, const void *b)
{

	return (strcmp(((const struct ent *)a)->name,
	    ((const struct ent *)b)->name));
}

static void
snap(struct snap *s)
{
	struct dirent *de;
	struct stat st;
	struct ent *e;
	char target[PATH_MAX];
	ssize_t n;
	DIR *dir;
	int fd;

	s->n = 0;
	if ((fd = dup(dfd)) < 0 || (dir = fdopendir(fd)) == NULL)
		abort();
	rewinddir(dir);
	while ((de = readdir(dir)) != NULL) {
		if (strcmp(de->d_name, ".") == 0 ||
		    strcmp(de->d_name, "..") == 0)
			continue;
		if (s->n == NENT ||
		    fstatat(dfd, de->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0)
			abort();
		e = &s->e[s->n++];
		memset(e, 0, sizeof(*e));
		strlcpy(e->name, de->d_name, sizeof(e->name));
		e->mode = st.st_mode & 07777;
		e->uid = st.st_uid;
		e->size = st.st_size;
		e->mtime = st.st_mtim;
		if (S_ISDIR(st.st_mode))
			e->type = T_DIR;
		else if (S_ISLNK(st.st_mode)) {
			e->type = T_LNK;
			if ((n = readlinkat(dfd, de->d_name, target,
			    sizeof(target))) < 0)
				abort();
			e->hash = fnv((const uint8_t *)target, (size_t)n);
		} else if (S_ISREG(st.st_mode)) {
			e->type = T_REG;
			n = slurp(de->d_name, filebuf, sizeof(filebuf));
			e->hash = fnv(filebuf, (size_t)n);
		} else
			abort();
	}
	closedir(dir);
	qsort(s->e, s->n, sizeof(s->e[0]), by_ent);
}

static bool
same_ent(const struct ent *a, const struct ent *b)
{

	return (strcmp(a->name, b->name) == 0 && a->type == b->type &&
	    a->mode == b->mode && a->uid == b->uid && a->size == b->size &&
	    a->hash == b->hash && a->mtime.tv_sec == b->mtime.tv_sec &&
	    a->mtime.tv_nsec == b->mtime.tv_nsec);
}

static void
same_snap(const struct snap *a, const struct snap *b)
{
	int i;

	if (a->n != b->n)
		abort();
	for (i = 0; i < a->n; i++)
		if (!same_ent(&a->e[i], &b->e[i]))
			abort();
}

static struct ent *
find(struct snap *s, const char *name)
{
	int i;

	for (i = 0; i < s->n; i++)
		if (strcmp(s->e[i].name, name) == 0)
			return (&s->e[i]);
	return (NULL);
}

static void
drop(struct snap *s, const char *name)
{
	struct ent *e;

	if ((e = find(s, name)) == NULL)
		abort();
	*e = s->e[--s->n];
}

/* "<id>" plus suffix, and which ID, or -1 */
static int
which_id(const char *name, const char *suffix)
{
	char want[DEVICE_STORE_NAME_SIZE + 16];
	int i;

	for (i = 0; i < NIDS; i++) {
		device_store_file(ids[i], suffix, want);
		if (strcmp(name, want) == 0)
			return (i);
	}
	return (-1);
}

static bool
is_tmp(const char *name)
{

	return (which_id(name, ".device.tmp") >= 0 ||
	    which_id(name, ".cache.tmp") >= 0 ||
	    which_id(name, ".sdp.tmp") >= 0 ||
	    strcmp(name, DEVICE_STORE_ADAPTER_FILE ".tmp") == 0);
}

/* What read_ours() takes, as store.md section 4 says */
static bool
ours(const struct ent *e, uid_t uid)
{

	return (e->type == T_REG && e->uid == uid && (e->mode & 077) == 0);
}

struct cand {
	char				name[64];
	struct timespec			mtime;
	struct device_store_device	d;
};

static bool
newer(const struct cand *a, const struct cand *b)
{

	if (a->mtime.tv_sec != b->mtime.tv_sec)
		return (a->mtime.tv_sec > b->mtime.tv_sec);
	if (a->mtime.tv_nsec != b->mtime.tv_nsec)
		return (a->mtime.tv_nsec > b->mtime.tv_nsec);
	return (strcmp(a->name, b->name) < 0);
}

struct expect {
	struct snap			after;
	struct found			found;
	int				adapter_r;
	struct device_store_adapter	adapter;
	ssize_t				blob[2][NIDS];	/* or -errno */
	uint64_t			blob_hash[2][NIDS];
};

static const char *const blob_suffix[2] = { ".cache", ".sdp" };
static const size_t blob_max[2] = { DEVICE_STORE_CACHE_MAX,
    DEVICE_STORE_SDP_MAX };

/* A damaged file renamed: its entry under the new name. */
static void
rename_ent(struct snap *s, const char *name)
{
	struct ent *e, *old, moved;

	if ((e = find(s, name)) == NULL)
		abort();
	moved = *e;
	snprintf(moved.name, sizeof(moved.name), "%s.damaged", name);
	drop(s, name);
	if ((old = find(s, moved.name)) != NULL)
		*old = moved;
	else if (s->n < NENT)
		s->e[s->n++] = moved;
	else
		abort();
}

/* What a load as uid should do to the folder s, worked out here */
static void
expect(const struct snap *s, uid_t uid, struct expect *x)
{
	static struct cand c[NREC];
	struct device_store_device d;
	const struct ent *e;
	const char *why;
	ssize_t n;
	int i, j, k, nc = 0, r;
	bool used;

	memset(x, 0, sizeof(*x));
	x->after = *s;
	for (i = 0; i < s->n; i++) {
		e = &s->e[i];
		if (is_tmp(e->name)) {
			/* Deleted whoever owns it; unlinkat() keeps a folder */
			if (e->type != T_DIR)
				drop(&x->after, e->name);
			continue;
		}
		if (strcmp(e->name, DEVICE_STORE_ADAPTER_FILE) == 0) {
			if (!ours(e, uid))
				continue;
			n = slurp(e->name, filebuf, TEXT_MAX);
			why = NULL;
			r = device_store_adapter_parse((const char *)filebuf,
			    (size_t)n, &x->adapter, &why);
			if (r == DEVICE_STORE_NEWER) {
				memset(&x->adapter, 0, sizeof(x->adapter));
				x->adapter_r = r;
			} else if (r != 0) {
				memset(&x->adapter, 0, sizeof(x->adapter));
				rename_ent(&x->after, e->name);
			}
			continue;
		}
		if ((k = which_id(e->name, ".device")) < 0 || !ours(e, uid))
			continue;
		n = slurp(e->name, filebuf, TEXT_MAX);
		memset(&d, 0, sizeof(d));
		memcpy(d.id, ids[k], sizeof(d.id));
		why = NULL;
		r = device_store_parse((const char *)filebuf, (size_t)n, &d,
		    &why);
		if (r == DEVICE_STORE_DAMAGED)
			rename_ent(&x->after, e->name);
		else if (r == 0) {
			strlcpy(c[nc].name, e->name, sizeof(c[nc].name));
			c[nc].mtime = e->mtime;
			c[nc++].d = d;
		}
	}
	/* s is in name order, so c is. */
	for (i = 0; i < nc; i++) {
		used = true;
		for (j = 0; j < nc; j++)
			if (j != i && c[j].d.addr_type == c[i].d.addr_type &&
			    memcmp(c[j].d.addr, c[i].d.addr,
			    sizeof(c[i].d.addr)) == 0 && newer(&c[j], &c[i]))
				used = false;
		if (used)
			x->found.d[x->found.n++] = c[i].d;
	}
	/* The caches and SDP records, after the device files */
	for (k = 0; k < 2; k++)
		for (i = 0; i < NIDS; i++) {
			char name[DEVICE_STORE_NAME_SIZE];

			device_store_file(ids[i], blob_suffix[k], name);
			if ((e = find(&x->after, name)) == NULL) {
				x->blob[k][i] = -ENOENT;
				continue;
			}
			if (!ours(e, uid)) {
				x->blob[k][i] = -EPERM;
				continue;
			}
			if (e->size == 0 || e->size > (off_t)blob_max[k]) {
				x->blob[k][i] = -EFBIG;
				drop(&x->after, name);
				continue;
			}
			x->blob[k][i] = e->size;
			x->blob_hash[k][i] = e->hash;
		}
	qsort(x->after.e, x->after.n, sizeof(x->after.e[0]), by_ent);
}

static void
on_found(void *arg, const struct device_store_device *d)
{
	struct found *f = arg;

	if (f->n == NREC || device_store_valid(d, NULL) != 0)
		abort();
	f->d[f->n++] = *d;
}

static void
on_log(void *arg __unused, const char *file, const char *what)
{

	if (file == NULL || what == NULL || *what == '\0')
		abort();
}

/* fuzz_device_file.c's comparison: field by field */
static bool
same_device(const struct device_store_device *a,
    const struct device_store_device *b)
{

	return (memcmp(a->id, b->id, sizeof(a->id)) == 0 &&
	    memcmp(a->addr, b->addr, sizeof(a->addr)) == 0 &&
	    a->addr_type == b->addr_type && a->transport == b->transport &&
	    a->last == b->last && a->reconnect == b->reconnect &&
	    a->name_len == b->name_len &&
	    memcmp(a->name, b->name, a->name_len) == 0 &&
	    a->alias_len == b->alias_len &&
	    memcmp(a->alias, b->alias, a->alias_len) == 0 &&
	    strcmp(a->kind, b->kind) == 0 &&
	    strcmp(a->abilities, b->abilities) == 0 &&
	    a->have_hid == b->have_hid && a->hid_vendor == b->hid_vendor &&
	    a->hid_product == b->hid_product &&
	    a->hid_version == b->hid_version &&
	    a->ltk.have == b->ltk.have &&
	    memcmp(a->ltk.key, b->ltk.key, sizeof(a->ltk.key)) == 0 &&
	    a->ltk.size == b->ltk.size &&
	    a->ltk.authenticated == b->ltk.authenticated &&
	    a->ltk.sc == b->ltk.sc && a->ltk.ediv == b->ltk.ediv &&
	    memcmp(a->ltk.rand, b->ltk.rand, sizeof(a->ltk.rand)) == 0 &&
	    a->irk.have == b->irk.have &&
	    memcmp(a->irk.key, b->irk.key, sizeof(a->irk.key)) == 0 &&
	    a->link.have == b->link.have &&
	    memcmp(a->link.key, b->link.key, sizeof(a->link.key)) == 0 &&
	    a->link.authenticated == b->link.authenticated &&
	    a->link.sc == b->link.sc);
}

/* One load as uid, checked against x; the devices it found into *f */
static void
load(uid_t uid, const struct expect *x, struct found *f)
{
	struct device_store_adapter a;
	struct snap after;
	ssize_t n;
	int i, k, r;

	memset(&a, 0xa5, sizeof(a));
	r = device_store_adapter_load(dfd, uid, &a, on_log, NULL);
	if (r != x->adapter_r || a.name_len != x->adapter.name_len ||
	    a.ssp_off != x->adapter.ssp_off ||
	    memcmp(a.name, x->adapter.name, a.name_len) != 0)
		abort();
	memset(f, 0, sizeof(*f));
	r = device_store_load(dfd, uid, on_found, on_log, f);
	if (r != f->n || f->n != x->found.n)
		abort();
	for (i = 0; i < f->n; i++)
		if (!same_device(&f->d[i], &x->found.d[i]))
			abort();
	for (k = 0; k < 2; k++)
		for (i = 0; i < NIDS; i++) {
			errno = 0;
			n = (k == 0 ? device_store_cache_load :
			    device_store_sdp_load)(dfd, uid, ids[i], filebuf,
			    blob_max[k], on_log, NULL);
			if (n < 0 ? x->blob[k][i] != -errno :
			    n != x->blob[k][i] ||
			    fnv(filebuf, (size_t)n) != x->blob_hash[k][i])
				abort();
		}
	snap(&after);
	same_snap(&after, &x->after);
}

/* The folder emptied, folders in it too, and made again */
static void
wipe(void)
{
	struct dirent *de;
	DIR *dir;

	if (dfd >= 0) {
		close(dfd);
		dfd = -1;
	}
	if ((dir = opendir(store)) != NULL) {
		while ((de = readdir(dir)) != NULL)
			if (strcmp(de->d_name, ".") != 0 &&
			    strcmp(de->d_name, "..") != 0 &&
			    unlinkat(dirfd(dir), de->d_name, 0) != 0)
				(void)unlinkat(dirfd(dir), de->d_name,
				    AT_REMOVEDIR);
		closedir(dir);
	}
	(void)rmdir(store);
}

static void
write_file(const char *name, const uint8_t *p, size_t n, uint8_t m)
{
	struct timespec ts[2];
	int fd;

	if ((fd = openat(dfd, name, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC,
	    (m & 1) != 0 ? 0640 : 0600)) < 0)
		abort();
	/* Whatever the umask */
	if (fchmod(fd, (m & 1) != 0 ? 0640 : 0600) != 0 ||
	    (n > 0 && write(fd, p, n) != (ssize_t)n))
		abort();
	ts[0].tv_sec = ts[1].tv_sec = 1000000000 + ((m >> 1) & 3);
	ts[0].tv_nsec = ts[1].tv_nsec = 0;
	if (futimens(fd, ts) != 0)
		abort();
	close(fd);
}

/* A valid file's text, one line perhaps replaced from the input */
static size_t
valid_text(struct fa_in *in, bool adapter, bool change, uint8_t *out)
{
	const char *t, *p, *nl;
	uint8_t v = 0, li = 0, len = 0;
	size_t n, o = 0;
	int line = 0;

	if (adapter)
		t = adapter_tpl;
	else {
		(void)fa_get(in, &v);
		t = tpl[v % NTPL][(v / 4) % NADDR];
	}
	if (!change) {
		n = strlen(t);
		memcpy(out, t, n);
		return (n);
	}
	(void)fa_get(in, &li);
	(void)fa_get(in, &len);
	for (p = t, n = 0; *p != '\0'; p++)
		n += *p == '\n';
	li %= n == 0 ? 1 : n;
	for (p = t; *p != '\0'; p = nl + 1, line++) {
		nl = strchr(p, '\n');
		if (line == li) {
			o += fa_take(in, out + o, len % 64);
			out[o++] = '\n';
		} else {
			memcpy(out + o, p, (size_t)(nl - p + 1));
			o += (size_t)(nl - p + 1);
		}
	}
	return (o);
}

static void
contents(struct fa_in *in, const char *name, int kind, uint8_t c,
    uint8_t m)
{
	static uint8_t buf[BIG];
	uint8_t hi = 0, lo = 0;
	size_t n = 0;
	bool blob = kind == 5 || kind == 6, adapter = kind == 7 || kind == 8;

	switch (c % 4) {
	case 0:
		if (blob && (c & 4) != 0) {
			n = blob_max[kind == 5 ? 0 : 1] + 1;
			memset(buf, 0, n);
			break;
		}
		(void)fa_get(in, &hi);
		(void)fa_get(in, &lo);
		n = fa_take(in, buf, (size_t)((hi << 8 | lo) % 5000));
		break;
	case 1:
	case 2:
		if (blob) {
			memset(buf, 0x5a, n = 16);
			break;
		}
		n = valid_text(in, adapter, c % 4 == 1, buf);
		break;
	default:
		break;
	}
	write_file(name, buf, n, m);
}

static void
lay_out(struct fa_in *in)
{
	static const char *const suffix[] = { ".device", ".device.tmp",
	    ".cache.tmp", ".sdp.tmp", ".device.damaged", ".cache", ".sdp" };
	static const char junk_chars[] = "ad0f9.-_x";
	char name[64];
	uint8_t k, i, c, m, v = 0;
	size_t len, j;
	int r;

	for (r = 0; r < NREC; r++) {
		if (!fa_get(in, &k) || !fa_get(in, &i) || !fa_get(in, &c) ||
		    !fa_get(in, &m))
			return;
		k %= 12;
		i %= NIDS;
		if (k <= 6)
			device_store_file(ids[i], suffix[k], name);
		else if (k == 7)
			strlcpy(name, DEVICE_STORE_ADAPTER_FILE, sizeof(name));
		else if (k == 8)
			strlcpy(name, DEVICE_STORE_ADAPTER_FILE ".tmp",
			    sizeof(name));
		else if (k == 9) {
			(void)fa_get(in, &v);
			len = v % 12 + 1;
			for (j = 0; j < len; j++) {
				(void)fa_get(in, &v);
				name[j] = junk_chars[v % (sizeof(junk_chars) - 1)];
			}
			name[len] = '\0';
			if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
				continue;
		} else
			device_store_file(ids[i], (m & 0x80) != 0 ?
			    ".device.tmp" : ".device", name);
		if (faccessat(dfd, name, F_OK, AT_SYMLINK_NOFOLLOW) == 0)
			continue;
		if (k == 10) {
			if (mkdirat(dfd, name, 0700) != 0)
				abort();
		} else if (k == 11) {
			if (symlinkat(outside, dfd, name) != 0)
				abort();
		} else
			contents(in, name, k, c, m);
	}
}

/* The file outside the folder: its size, time and contents */
static void
outside_ent(struct snap *s)
{
	struct stat st;
	ssize_t n;
	int fd;

	memset(s, 0, sizeof(*s));
	if ((fd = open(outside, O_RDONLY | O_CLOEXEC)) < 0 ||
	    fstat(fd, &st) != 0)
		abort();
	n = read(fd, filebuf, sizeof(filebuf));
	close(fd);
	if (n < 0)
		abort();
	s->n = 1;
	s->e[0].size = st.st_size;
	s->e[0].mtime = st.st_mtim;
	s->e[0].hash = fnv(filebuf, (size_t)n);
}

static void
one(const uint8_t *data, size_t size)
{
	struct fa_in in = { data, size };
	static struct snap s0, s1, s2, out0, out1;
	static struct expect x;
	static struct found f1, f2;
	uint8_t flags = 0;
	int fds, i;

	fds = fa_fds();
	fa_count_start();
	if (mkdir(store, 0700) != 0 ||
	    (dfd = open(store, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) < 0)
		abort();
	outside_ent(&out0);
	(void)fa_get(&in, &flags);
	lay_out(&in);
	snap(&s0);
	if ((flags & 1) != 0) {
		expect(&s0, geteuid() + 1, &x);
		/* As another user: only temporary files may go. */
		if (x.found.n != 0 || x.adapter_r != 0)
			abort();
		load(geteuid() + 1, &x, &f1);
		snap(&s0);
	}
	expect(&s0, geteuid(), &x);
	load(geteuid(), &x, &f1);
	snap(&s1);
	/* Again: nothing left to do, the same devices */
	expect(&s1, geteuid(), &x);
	same_snap(&x.after, &s1);
	load(geteuid(), &x, &f2);
	snap(&s2);
	same_snap(&s1, &s2);
	if (f1.n != f2.n)
		abort();
	for (i = 0; i < f1.n; i++)
		if (!same_device(&f1.d[i], &f2.d[i]))
			abort();
	outside_ent(&out1);
	same_snap(&out0, &out1);
	wipe();
	fa_count_end();
	if (fa_fds() != fds)
		abort();
}

static void
make_templates(void)
{
	struct device_store_device d;
	struct device_store_adapter a;
	char text[TEXT_MAX];
	int t, i, n, fd;

	for (i = 0; i < NIDS; i++)
		memset(ids[i], 0x11 * (i + 1), sizeof(ids[i]));
	for (t = 0; t < NTPL; t++)
		for (i = 0; i < NADDR; i++) {
			memset(&d, 0, sizeof(d));
			d.addr[0] = (uint8_t)i;
			d.addr[1] = 0x22;
			d.addr[2] = 0x33;
			d.addr[3] = 0x44;
			d.addr[4] = 0x55;
			d.reconnect = 1;
			switch (t) {
			case 0:	/* LE, a static random address, keys */
				d.addr[5] = 0xc6;
				d.addr_type = DEVICE_STORE_ADDR_RANDOM_STATIC;
				d.transport = DEVICE_STORE_LE;
				memcpy(d.name, "Mouse", d.name_len = 5);
				strlcpy(d.kind, "hid", sizeof(d.kind));
				d.ltk.have = 1;
				memset(d.ltk.key, 0x71, sizeof(d.ltk.key));
				d.ltk.size = 16;
				d.ltk.sc = 1;
				d.irk.have = 1;
				memset(d.irk.key, 0x72, sizeof(d.irk.key));
				break;
			case 1:	/* Classic, a link key */
				d.addr[5] = 0x06;
				d.transport = DEVICE_STORE_CLASSIC;
				memcpy(d.name, "Speaker", d.name_len = 7);
				d.link.have = 1;
				memset(d.link.key, 0x73, sizeof(d.link.key));
				d.link.authenticated = 1;
				break;
			default:	/* both, the older LE pairing */
				d.addr[5] = 0x06;
				d.transport = DEVICE_STORE_BOTH;
				d.last = DEVICE_STORE_CLASSIC;
				memcpy(d.alias, "Pad", d.alias_len = 3);
				d.have_hid = 1;
				d.hid_vendor = 0x1234;
				d.hid_product = 0x5678;
				d.hid_version = 0x0100;
				d.ltk.have = 1;
				memset(d.ltk.key, 0x74, sizeof(d.ltk.key));
				d.ltk.size = 16;
				d.ltk.ediv = 0x2468;
				memset(d.ltk.rand, 0x75, sizeof(d.ltk.rand));
				d.link.have = 1;
				memset(d.link.key, 0x76, sizeof(d.link.key));
				break;
			}
			if (device_store_format(&d, tpl[t][i],
			    sizeof(tpl[t][i])) < 0)
				abort();
		}
	memset(&a, 0, sizeof(a));
	memcpy(a.name, "Laptop", a.name_len = 6);
	if (device_store_adapter_format(&a, adapter_tpl,
	    sizeof(adapter_tpl)) < 0)
		abort();
	/* The file outside: a valid device no load may find */
	memset(&d, 0, sizeof(d));
	memset(d.addr, 0xee, sizeof(d.addr));
	d.addr[5] = 0xff;
	d.addr_type = DEVICE_STORE_ADDR_RANDOM_STATIC;
	d.transport = DEVICE_STORE_LE;
	if ((n = device_store_format(&d, text, sizeof(text))) < 0)
		abort();
	(void)unlink(outside);
	if ((fd = open(outside, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC,
	    0600)) < 0 || write(fd, text, (size_t)n) != n)
		abort();
	close(fd);
}

int
LLVMFuzzerInitialize(int *argc __unused, char ***argv __unused)
{
	const char *w = getenv("FUZZ_WORK");

	if (w == NULL || *w == '\0') {
		fprintf(stderr, "fuzz_store_dir: FUZZ_WORK must name a "
		    "folder\n");
		exit(2);
	}
	if ((mkdir(w, 0700) != 0 && errno != EEXIST) ||
	    realpath(w, work) == NULL) {
		fprintf(stderr, "fuzz_store_dir: %s: %s\n", w,
		    strerror(errno));
		exit(2);
	}
	snprintf(store, sizeof(store), "%s/store", work);
	snprintf(outside, sizeof(outside), "%s/outside.device", work);
	wipe();
	make_templates();
	return (0);
}

int
LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static _Thread_local bool warmed;
	static const uint8_t warm[] = { 0x01, 0x00, 0x00, 0x02, 0x00,
	    0x07, 0x00, 0x02, 0x00, 0x0b, 0x01, 0x00, 0x00 };

	if (!warmed) {
		warmed = true;
		fa_counting = false;
		(void)strerror(EIO);
		one(warm, sizeof(warm));
		fa_counting = true;
	}
	one(data, size);
	return (0);
}
