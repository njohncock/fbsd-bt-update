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
 * Report descriptors shared by the bthid test programs, written from
 * FreeBSD's own sources only (PROVENANCE K79).
 */

#ifndef _BTHID_DESCS_H_
#define	_BTHID_DESCS_H_

#include <stdint.h>

/*
 * A touchpad that hmt and hconf accept (hmt_hid_parse() in hmt.c, and
 * hconf.c), written from FreeBSD's own sources: the item bytes as
 * hid_get_item() in hid.c reads them (prefix = tag << 4 | type << 2 |
 * size; Main 0, Global 1, Local 2), the usages from hid.h, and the
 * collection types from hidrdesc.h.  Input report 1 is one finger, the
 * contact count and the touchpad's own button.  Feature reports: 2 is
 * Contact Count Maximum and 3 Button Type, which hmt asks for while
 * attaching; 4 is Input Mode, which hconf sets for hmt.
 */
static const uint8_t touchpad_desc[] = {
	0x05, 0x0d,		/* Usage Page (Digitizers)		*/
	0x09, 0x05,		/* Usage (Touch Pad)			*/
	0xa1, 0x01,		/* Collection (Application)		*/
	0x85, 0x01,		/*   Report ID (1)			*/
	0x09, 0x22,		/*   Usage (Finger)			*/
	0xa1, 0x00,		/*   Collection (Physical)		*/
	0x09, 0x42,		/*     Usage (Tip Switch)		*/
	0x15, 0x00,		/*     Logical Minimum (0)		*/
	0x25, 0x01,		/*     Logical Maximum (1)		*/
	0x75, 0x01,		/*     Report Size (1)			*/
	0x95, 0x01,		/*     Report Count (1)			*/
	0x81, 0x02,		/*     Input (Data,Var,Abs)		*/
	0x75, 0x07,		/*     Report Size (7)			*/
	0x81, 0x01,		/*     Input (Const)			*/
	0x09, 0x51,		/*     Usage (Contact Identifier)	*/
	0x25, 0x0f,		/*     Logical Maximum (15)		*/
	0x75, 0x08,		/*     Report Size (8)			*/
	0x81, 0x02,		/*     Input (Data,Var,Abs)		*/
	0x05, 0x01,		/*     Usage Page (Generic Desktop)	*/
	0x09, 0x30,		/*     Usage (X)			*/
	0x26, 0xff, 0x0f,	/*     Logical Maximum (4095)		*/
	0x75, 0x10,		/*     Report Size (16)			*/
	0x81, 0x02,		/*     Input (Data,Var,Abs)		*/
	0x09, 0x31,		/*     Usage (Y)			*/
	0x81, 0x02,		/*     Input (Data,Var,Abs)		*/
	0xc0,			/*   End Collection			*/
	0x05, 0x0d,		/*   Usage Page (Digitizers)		*/
	0x09, 0x54,		/*   Usage (Contact Count)		*/
	0x25, 0x05,		/*   Logical Maximum (5)		*/
	0x75, 0x08,		/*   Report Size (8)			*/
	0x81, 0x02,		/*   Input (Data,Var,Abs)		*/
	0x05, 0x09,		/*   Usage Page (Button)		*/
	0x09, 0x01,		/*   Usage (Button 1)			*/
	0x25, 0x01,		/*   Logical Maximum (1)		*/
	0x75, 0x01,		/*   Report Size (1)			*/
	0x81, 0x02,		/*   Input (Data,Var,Abs)		*/
	0x75, 0x07,		/*   Report Size (7)			*/
	0x81, 0x01,		/*   Input (Const)			*/
	0x05, 0x0d,		/*   Usage Page (Digitizers)		*/
	0x85, 0x02,		/*   Report ID (2)			*/
	0x09, 0x55,		/*   Usage (Contact Count Maximum)	*/
	0x25, 0x05,		/*   Logical Maximum (5)		*/
	0x75, 0x08,		/*   Report Size (8)			*/
	0xb1, 0x02,		/*   Feature (Data,Var,Abs)		*/
	0x85, 0x03,		/*   Report ID (3)			*/
	0x09, 0x59,		/*   Usage (Button Type)		*/
	0xb1, 0x02,		/*   Feature (Data,Var,Abs)		*/
	0xc0,			/* End Collection			*/
	0x09, 0x0e,		/* Usage (Device Configuration)		*/
	0xa1, 0x01,		/* Collection (Application)		*/
	0x85, 0x04,		/*   Report ID (4)			*/
	0x09, 0x52,		/*   Usage (Input Mode)			*/
	0xb1, 0x02,		/*   Feature (Data,Var,Abs)		*/
	0xc0,			/* End Collection			*/
};

#define	TP_NAME			"bthid fake touchpad"
#define	TP_FEATURE		3	/* report_type of a feature report */
#define	TP_RID_CONT_MAX		2
#define	TP_RID_BTN_TYPE		3
#define	TP_RID_INPUT_MODE	4
#define	TP_INPUT_MODE_MT	3	/* HCONF_INPUT_MODE_MT_TOUCHPAD, hconf.h */
/*
 * A vendor-defined device that no driver but hidraw takes: a 4-byte
 * input report and a 4-byte feature report, no report IDs.  Usage Page
 * 0xFF00 is a two-byte Global item (prefix 0x06).
 */
static const uint8_t vendor_desc[] = {
	0x06, 0x00, 0xff,	/* Usage Page (Vendor 0xFF00)		*/
	0x09, 0x01,		/* Usage (1)				*/
	0xa1, 0x01,		/* Collection (Application)		*/
	0x09, 0x01,		/*   Usage (1)				*/
	0x15, 0x00,		/*   Logical Minimum (0)		*/
	0x26, 0xff, 0x00,	/*   Logical Maximum (255)		*/
	0x75, 0x08,		/*   Report Size (8)			*/
	0x95, 0x04,		/*   Report Count (4)			*/
	0x81, 0x02,		/*   Input (Data,Var,Abs)		*/
	0x09, 0x02,		/*   Usage (2)				*/
	0xb1, 0x02,		/*   Feature (Data,Var,Abs)		*/
	0xc0,			/* End Collection			*/
};

#define	VENDOR_REPORT_LEN	4

#endif /* _BTHID_DESCS_H_ */
