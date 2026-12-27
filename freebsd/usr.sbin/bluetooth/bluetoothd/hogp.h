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
 * HID over GATT, the Report Host's side, on gatt.c.
 *
 * hogp_start() runs what HOGP v1.2 Section 4 asks of a Report Host after
 * each connection: discover every HID Service, the Device Information
 * and Battery services, and their characteristics; the descriptors of
 * every Report and Report Map; read the Report References, Report Maps,
 * HID Information and PnP ID; and enable notifications on every Input
 * Report.
 *
 * A device may have several HID Services (HOGP Section 2.5), each with
 * its own Report Map, whose Report IDs may repeat those of another, so
 * each is used on its own, as one HID device.  A service is known by its
 * index: its place among the device's HID Services in handle order,
 * counting those that cannot be used.  Reports go both ways in the form
 * a HID driver uses: the Report ID, if the service's reports have one,
 * then the data (HOGP Section 4.8.1).
 */

#ifndef _HOGP_H_
#define _HOGP_H_

#include <stddef.h>
#include <stdint.h>

#include "gatt.h"

#define	HOGP_ERR_NO_HID_SERVICE	(-10)	/* the device has no HID Service */
#define	HOGP_ERR_NO_REPORTS	(-11)	/* nor one that can be used */

#define	HOGP_MAX_SERVICES	8	/* HID, DIS and Battery together */
#define	HOGP_MAX_REPORTS	32	/* Reports of all HID Services */

/* Report Type, HIDS Table 2.7 */
#define	HOGP_REPORT_INPUT	0x01
#define	HOGP_REPORT_OUTPUT	0x02
#define	HOGP_REPORT_FEATURE	0x03

/* HID Information flags, HIDS Table 2.16 */
#define	HOGP_FLAG_REMOTE_WAKE		0x01
#define	HOGP_FLAG_NORMALLY_CONNECTABLE	0x02

struct hogp;

/* The device */
struct hogp_info {
	int		have_pnp;	/* PnP ID, DIS (HOGP 4.16) */
	uint8_t		vendor_id_source;
	uint16_t	vendor_id;
	uint16_t	product_id;
	uint16_t	version;
	int		nservices;	/* HID Services found */
	int		have_battery;	/* a Battery Service */
};

/*
 * One HID Service.  It is usable if its Report Map was read and it has
 * an Input Report with notifications enabled.
 */
struct hogp_service {
	int		 usable;
	uint16_t	 bcd_hid;	/* HID Information */
	uint8_t		 country_code;
	uint8_t		 flags;
	int		 ninput;	/* Input Reports enabled */
	int		 noutput;
	const uint8_t	*report_map;
	size_t		 report_map_len;
};

struct hogp_ops {
	/*
	 * Setup is over: 0 if at least one service is usable, or an error
	 * (gatt.h, an ATT code, HOGP_ERR_*).
	 */
	void	(*ready)(void *arg, int error);
	/* An Input Report of service index: [Report ID,] data */
	void	(*input)(void *arg, int index, const uint8_t *report,
		    size_t len);
	/*
	 * The Battery Level of the first Battery Service, 0 to 100 (BAS
	 * 3.1, GSS 3.30; task F6a): read at each setup, then notified if
	 * the device can.  May come before ready().  NULL: not wanted.
	 */
	void	(*battery)(void *arg, int level);
};

/*
 * hogp_free() stops the notifications it enabled, turning them off at the
 * device if the bearer still works.  Call it before gatt_free(), and not
 * while setup is still running unless gatt_free() follows at once: the
 * client calls back into it for every procedure it started.
 */
struct hogp	*hogp_new(struct gatt_client *gc, const struct hogp_ops *ops,
		    void *arg);
void		 hogp_free(struct hogp *h);
int		 hogp_start(struct hogp *h);

/*
 * The cache (task F4b, D147).  hogp_start_cached() starts from one made
 * by hogp_cache(), or returns -1 if it is not one, and the caller then
 * uses hogp_start().  It reads the Database Hash, if the device has one,
 * and discovers the device instead if the hash differs.  A Service
 * Changed indication, during setup or after it, makes it discover the
 * device again, and call ready() again.  hogp_discovered() says that the
 * last setup discovered the device, and hogp_cache() then writes the
 * cache into buf: its length, or 0 if there is none or it does not fit.
 */
#define	HOGP_CACHE_MAX	8192
int		 hogp_start_cached(struct hogp *h, const uint8_t *cache,
		    size_t len);
int		 hogp_discovered(const struct hogp *h);
size_t		 hogp_cache(const struct hogp *h, uint8_t *buf, size_t size);

/*
 * After a setup from the cache, reads the Report Maps and Report
 * References again (store.md section 5): cb(arg, 1) if they differ, just
 * before it discovers the device again and calls ready() again, or
 * cb(arg, 0).  -1 if the last setup was not one from the cache.  The
 * hogp must not be freed before cb is called.
 */
typedef void	hogp_verify_cb(void *arg, int changed);
int		 hogp_verify(struct hogp *h, hogp_verify_cb *cb, void *arg);
const struct hogp_info *hogp_info(const struct hogp *h);

/* Service index, or NULL if there is none with that index. */
const struct hogp_service *hogp_service(const struct hogp *h, int index);
/* The phase setup ended in, for the log: "services", "reads" and so on. */
const char	*hogp_phase(const struct hogp *h);

/* An output report to service index: [Report ID,] data.  0 or -1. */
int		 hogp_output(struct hogp *h, int index, const uint8_t *report,
		    size_t len);

#endif /* !_HOGP_H_ */
