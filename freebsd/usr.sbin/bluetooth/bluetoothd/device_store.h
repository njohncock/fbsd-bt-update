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
 * Saved devices: one text file for each known device, as docs/store.md
 * describes.  This part turns a device into the text of its file and
 * back.  Reading is strict: a file that this version would not have
 * written is damaged, so that a fault never yields half a device.
 *
 * Byte order.  Addresses are kept least significant octet first, as in
 * le_crypto.h, and written most significant first, as people write them.
 * Keys and Rand are kept and written in the order of their SMP commands
 * (Core, Vol 3 Part H, Sections 3.6.2 to 3.6.4).
 */

#ifndef _DEVICE_STORE_H_
#define _DEVICE_STORE_H_

#include <sys/types.h>

#include <stddef.h>
#include <stdint.h>

#define	DEVICE_STORE_VERSION		0
#define	DEVICE_STORE_FILE_MAX		4096	/* store.md, section 4 */
#define	DEVICE_STORE_ID_SIZE		16	/* 128 random bits */
#define	DEVICE_STORE_ADDR_SIZE		6
#define	DEVICE_STORE_KEY_SIZE		16	/* Part H 3.6.2, 3.6.4 */
#define	DEVICE_STORE_NAME_MAX		248	/* Device Name, Part C 12.1 */
#define	DEVICE_STORE_DEVICES_MAX	256	/* each adapter, store.md 4 */

/*
 * The rights an adapter's directory descriptor needs, for
 * cap_rights_init(), from rights(4): CAP_LOOKUP for openat and unlinkat;
 * CAP_CREATE, CAP_WRITE and CAP_FTRUNCATE for the temporary file;
 * CAP_READ for reading files and getdirentries; CAP_FSTAT; CAP_SEEK for
 * rewinddir; CAP_FSYNC; CAP_RENAMEAT_SOURCE and _TARGET; CAP_UNLINKAT for
 * unlinkat and for a rename that replaces a file (K55).  Files opened
 * through the descriptor get its rights.  Tested one by one in
 * device_store_test (task B5).
 */
#define	DEVICE_STORE_NRIGHTS	11
#define	DEVICE_STORE_RIGHTS						\
	CAP_LOOKUP, CAP_CREATE, CAP_WRITE, CAP_FTRUNCATE, CAP_READ,	\
	CAP_FSTAT, CAP_SEEK, CAP_FSYNC, CAP_RENAMEAT_SOURCE,		\
	CAP_RENAMEAT_TARGET, CAP_UNLINKAT
#define	DEVICE_STORE_KIND_MAX		32
#define	DEVICE_STORE_ABILITIES_MAX	128

/* Address types, the values of SMP's AddrType (Part H 3.6.5) */
#define	DEVICE_STORE_ADDR_PUBLIC	0
#define	DEVICE_STORE_ADDR_RANDOM_STATIC	1

/* Transports, and the one last used */
#define	DEVICE_STORE_LE			1
#define	DEVICE_STORE_CLASSIC		2
#define	DEVICE_STORE_BOTH		3

/* device_store_parse() results */
#define	DEVICE_STORE_DAMAGED		(-1)
#define	DEVICE_STORE_NEWER		(-2)	/* a newer format version */

struct device_store_ltk {
	uint8_t		have;
	uint8_t		key[DEVICE_STORE_KEY_SIZE];
	uint8_t		size;		/* 7 to 16 octets, Part H 2.3.4 */
	uint8_t		authenticated;	/* MITM protection */
	uint8_t		sc;		/* Secure Connections */
	uint16_t	ediv;		/* without SC only, else 0 */
	uint8_t		rand[8];	/* without SC only, else 0 */
};

struct device_store_irk {
	uint8_t		have;
	uint8_t		key[DEVICE_STORE_KEY_SIZE];
};

struct device_store_link {
	uint8_t		have;
	uint8_t		key[DEVICE_STORE_KEY_SIZE];
	uint8_t		authenticated;
	uint8_t		sc;
};

struct device_store_device {
	uint8_t		id[DEVICE_STORE_ID_SIZE];	/* the file's name */
	uint8_t		addr[DEVICE_STORE_ADDR_SIZE];	/* identity address */
	uint8_t		addr_type;
	uint8_t		transport;
	uint8_t		last;		/* for DEVICE_STORE_BOTH, or 0 */
	uint8_t		reconnect;
	uint8_t		name[DEVICE_STORE_NAME_MAX];	/* any octets */
	size_t		name_len;			/* 0: none */
	uint8_t		alias[DEVICE_STORE_NAME_MAX];
	size_t		alias_len;
	char		kind[DEVICE_STORE_KIND_MAX + 1];	/* "": none */
	char		abilities[DEVICE_STORE_ABILITIES_MAX + 1];
	uint8_t		have_hid;	/* vendor numbers issued by USB */
	uint16_t	hid_vendor;
	uint16_t	hid_product;
	uint16_t	hid_version;
	struct device_store_ltk		ltk;
	struct device_store_irk		irk;
	struct device_store_link	link;
};

/*
 * The text of a device's file, into buf: its length, or -1 with errno
 * EINVAL for a device that could not be read back, ENOSPC if it does not
 * fit.  The ID is not written: it is the file's name.
 */
int	device_store_format(const struct device_store_device *d, char *buf,
	    size_t size);

/*
 * A file's text, into *d, all but the ID: 0, DEVICE_STORE_DAMAGED or
 * DEVICE_STORE_NEWER.  *d is changed only on success.  If why is not
 * NULL it is set to a short reason for the log.
 */
int	device_store_parse(const char *buf, size_t len,
	    struct device_store_device *d, const char **why);

/* What device_store_format() checks; 0 or -1. */
int	device_store_valid(const struct device_store_device *d,
	    const char **why);

/*
 * Files in an adapter's directory, given as a descriptor opened at start
 * (store.md, section 3): "<id>.device", "<id>.cache", "<id>.sdp" and,
 * while one is being saved, the same with ".tmp" after it, the ID as 32
 * lower-case hex digits.
 */
#define	DEVICE_STORE_NAME_SIZE	(2 * DEVICE_STORE_ID_SIZE + 12)	/* .tmp */

void	device_store_new_id(uint8_t id[DEVICE_STORE_ID_SIZE]);
void	device_store_file(const uint8_t id[DEVICE_STORE_ID_SIZE],
	    const char *suffix, char name[DEVICE_STORE_NAME_SIZE]);

/*
 * Save a device under its ID, replacing its file in one step: 0, or -1
 * with errno.  After -1 the old file is still there, unless errno is
 * EIO, from flushing the directory: the new file is then in place but
 * may not survive a power cut.
 */
int	device_store_save(int dirfd, const struct device_store_device *d);

/*
 * A device's GATT cache, "<id>.cache" (store.md section 5): bytes from
 * the engine, not looked into here.  Saved as a device file is; deleted,
 * 0 also if there was none; read only as store.md section 4 says, into
 * buf of size bytes: its length, or -1 with errno ENOENT (none), EPERM
 * (not ours, logged) or EFBIG (empty or longer than size: deleted, as a
 * damaged cache is, and logged).
 */
#define	DEVICE_STORE_CACHE_MAX	65536	/* store.md, section 4 */

int	device_store_cache_save(int dirfd,
	    const uint8_t id[DEVICE_STORE_ID_SIZE], const uint8_t *cache,
	    size_t len);
int	device_store_cache_delete(int dirfd,
	    const uint8_t id[DEVICE_STORE_ID_SIZE]);

/*
 * A Classic device's SDP record, "<id>.sdp" (store.md section 5, task
 * G7b, D456): bytes from the Classic engine, saved, deleted and read as
 * the cache is, with its own limit.  Its own file, so that a device with
 * both transports keeps both engines' layouts.
 */
#define	DEVICE_STORE_SDP_MAX	8192

int	device_store_sdp_save(int dirfd,
	    const uint8_t id[DEVICE_STORE_ID_SIZE], const uint8_t *sdp,
	    size_t len);
int	device_store_sdp_delete(int dirfd,
	    const uint8_t id[DEVICE_STORE_ID_SIZE]);

/* Delete a device's files; 0 if none are left, or -1 with errno. */
int	device_store_forget(int dirfd, const uint8_t id[DEVICE_STORE_ID_SIZE]);

/*
 * Read an adapter's directory, as store.md section 4 says: found() is
 * called for each usable device, in file name order, and log() for each
 * file left out, deleted or renamed.  Only files owned by uid and closed
 * to everyone else are read.  Returns the number of devices found, or -1
 * with errno if the directory cannot be read.
 */
typedef void	device_store_found_cb(void *arg,
		    const struct device_store_device *d);
typedef void	device_store_log_cb(void *arg, const char *file,
		    const char *what);

int	device_store_load(int dirfd, uid_t uid, device_store_found_cb *found,
	    device_store_log_cb *log, void *arg);
ssize_t	device_store_cache_load(int dirfd, uid_t uid,
	    const uint8_t id[DEVICE_STORE_ID_SIZE], uint8_t *buf, size_t size,
	    device_store_log_cb *log, void *arg);
ssize_t	device_store_sdp_load(int dirfd, uid_t uid,
	    const uint8_t id[DEVICE_STORE_ID_SIZE], uint8_t *buf, size_t size,
	    device_store_log_cb *log, void *arg);

/*
 * The adapter's own settings, in "adapter" beside its devices (store.md,
 * section 1; D123): "bluetooth-adapter 0", an optional "name" line as a
 * device's, "end".  Format, parse and save as for devices.  load: 0 with
 * *a read, or cleared if there is no usable file (a damaged one is put
 * aside as "adapter.damaged" and logged); DEVICE_STORE_NEWER if a newer
 * version's file is there, left alone.
 */
#define	DEVICE_STORE_ADAPTER_FILE	"adapter"

struct device_store_adapter {
	uint8_t		name[DEVICE_STORE_NAME_MAX];	/* any octets */
	size_t		name_len;			/* 0: none */
	uint8_t		ssp_off;	/* `ssp off`, version 1 (G2b2b) */
};

int	device_store_adapter_format(const struct device_store_adapter *a,
	    char *buf, size_t size);
int	device_store_adapter_parse(const char *buf, size_t len,
	    struct device_store_adapter *a, const char **why);
int	device_store_adapter_save(int dirfd,
	    const struct device_store_adapter *a);
int	device_store_adapter_load(int dirfd, uid_t uid,
	    struct device_store_adapter *a, device_store_log_cb *log,
	    void *arg);

#ifdef DEVICE_STORE_TESTING
/* Called at each step of device_store_save(), for the tests only. */
extern void	(*device_store_step)(int step);
#endif

#endif /* !_DEVICE_STORE_H_ */
