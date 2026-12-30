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
 * Input devices: one /dev/bthid instance for each HID Service of a known
 * device (docs/bthid.md, section 2), as engine.md section 5 says.
 *
 * An instance is created when the device's HID setup is over on a
 * secured link, and kept while the device sleeps (O2): its link is set
 * down, and up again when the device returns with the same descriptor.
 * One that comes back with another descriptor, or whose link dropped
 * before the kernel said READY, is made again.  Output reports from the
 * kernel go to the device; while it sleeps the newest is kept, and it is
 * sent again when the device returns.  SET and GET are answered
 * EOPNOTSUPP until feature reports are done.  When the link drops, what
 * was held is released first (bthid.md, section 6; hid_release.h).
 *
 * The descriptors are registered for reading in the daemon's kqueue,
 * whose events for them are passed to hid_io().
 */
#ifndef _HID_H_
#define	_HID_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "engine.h"

#define	HID_INSTANCES_MAX	32	/* BTHID_MAX_DEVICES by default */
#define	HID_DEVICE_ID_SIZE	(32 + 1 + 3 + 1)	/* "<id>-<index>" */

struct hid;

/* Sends an output report, [Report ID,] data, to a device's service. */
typedef void	hid_send_fn(void *arg, uint32_t dev, int index,
		    const uint8_t *report, size_t len);

/*
 * A SET or GET record from the kernel, while the link is up (G7b): 0 if
 * taken, hid_answer() telling the result later; else the error answered
 * at once.  data, len: SET's report, as bthid gives it.
 */
typedef int	hid_ask_fn(void *arg, uint32_t dev, int index,
		    uint32_t sequence, bool get, uint8_t type, uint8_t id,
		    const uint8_t *data, size_t len);
struct hid	*hid_new(int kq, hid_send_fn *send, void *arg);
/* Without it, SET and GET are answered EOPNOTSUPP. */
void		 hid_set_ask(struct hid *h, hid_ask_fn *ask);
void		 hid_answer(struct hid *h, uint32_t dev, int index,
		    uint32_t sequence, int error, const uint8_t *data,
		    size_t len);
void		 hid_free(struct hid *h);

/*
 * A device's service is ready: make its instance, or set its link up
 * again.  name is text for people, cut to fit; device_id must be unique
 * among live instances.  Vendor numbers are passed on only for a PnP ID
 * whose vendor number the USB-IF issued (bthid.md, section 4).  0 or an
 * errno; failures are logged too.
 */
int		 hid_attach(struct hid *h, uint32_t dev, const char *device_id,
		    const uint8_t *name, size_t name_len,
		    const struct engine_hid_service *s);
/* An input report from a device, written to its instance. */
/* As hid_attach(), from a descriptor of up to BTHID_MAX_DESCRIPTOR
   octets and vendor numbers used only if usb (G7b: Classic). */
int		 hid_attach_map(struct hid *h, uint32_t dev,
		    const char *device_id, const uint8_t *name,
		    size_t name_len, int index, const uint8_t *map,
		    size_t map_len, bool usb, uint16_t vendor,
		    uint16_t product, uint16_t version);
void		 hid_input(struct hid *h, uint32_t dev, int index,
		    const uint8_t *report, size_t len);
/* The device's link dropped. */
void		 hid_link_down(struct hid *h, uint32_t dev);
/* Removes a device's instances. */
void		 hid_remove(struct hid *h, uint32_t dev);
/* A kqueue event for one of the descriptors; false if fd is not one. */
bool		 hid_io(struct hid *h, int fd, bool eof);
/* How many instances a device has, for the daemon and the tests. */
int		 hid_count(const struct hid *h, uint32_t dev);

#ifdef HID_TESTING
extern int	(*hid_open)(int *fd);
extern int	(*hid_ioctl)(int fd, unsigned long cmd, void *arg);
#endif

#endif /* !_HID_H_ */
