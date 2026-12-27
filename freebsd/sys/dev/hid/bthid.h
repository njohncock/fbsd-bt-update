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
 * The /dev/bthid interface: a program describes an input device, and
 * bthid gives it to hidbus.  Experimental, version 0: it may change
 * without notice until the version reaches 1.  See docs/bthid.md in
 * fbsd-bt-update.
 */

#ifndef _DEV_HID_BTHID_H_
#define	_DEV_HID_BTHID_H_

#include <sys/types.h>
#include <sys/ioccom.h>

#define	BTHID_VERSION		0

/* Limits, as BTHID_GET_INFO reports them (docs/bthid.md, section 3). */
#define	BTHID_MAX_NVLIST	8192
#define	BTHID_MAX_DESCRIPTOR	4096
#define	BTHID_MAX_REPORT	1024	/* Report with its ID byte */
#define	BTHID_RECORD_HEADER	16	/* Header of a record from read(2) */
#define	BTHID_MAX_RECORD	(BTHID_RECORD_HEADER + BTHID_MAX_REPORT)
#define	BTHID_QUEUE_LENGTH	64
#define	BTHID_TIMEOUT_MS	5000	/* Default of hw.bthid.timeout_ms */
#define	BTHID_MAX_NAME		79	/* Bytes, without the NUL */
#define	BTHID_MAX_DEVICES	32	/* Default of hw.bthid.max_devices */

/* Keys of the nvlist given to BTHID_CREATE. */
#define	BTHID_KEY_NAME		"name"
#define	BTHID_KEY_DEVICE_ID	"device-id"
#define	BTHID_KEY_DESCRIPTOR	"descriptor"
#define	BTHID_KEY_VENDOR	"vendor"
#define	BTHID_KEY_PRODUCT	"product"
#define	BTHID_KEY_VERSION	"version"

struct bthid_info {
	uint32_t	version;
	uint32_t	max_nvlist;
	uint32_t	max_descriptor;
	uint32_t	max_report;
	uint32_t	max_record;
	uint32_t	queue_length;
	uint32_t	timeout_ms;
	uint32_t	reserved;
};

_Static_assert(sizeof(struct bthid_info) == 32, "bthid_info is 32 bytes");

struct bthid_create {
	uint32_t	version;	/* BTHID_VERSION */
	uint32_t	length;		/* Size of the packed nvlist */
	uint64_t	data;		/* Its address */
};

_Static_assert(sizeof(struct bthid_create) == 16, "bthid_create is 16 bytes");

/* One record returned by read(2): this header, then length bytes. */
struct bthid_record {
	uint8_t		operation;	/* BTHID_OP_* */
	uint8_t		report_type;	/* 1 input, 2 output, 3 feature */
	uint8_t		report_id;
	uint8_t		reserved;
	uint32_t	sequence;	/* 0 when no answer is wanted */
	uint32_t	length;		/* Bytes that follow */
	uint32_t	value;		/* Depends on the operation */
};

_Static_assert(sizeof(struct bthid_record) == BTHID_RECORD_HEADER,
    "bthid_record is 16 bytes");

#define	BTHID_OP_READY		1	/* value: 0, or why attaching failed */
#define	BTHID_OP_OUTPUT		2
#define	BTHID_OP_SET		3
#define	BTHID_OP_GET		4

/* Group 'B', numbered from 32 (docs/log.md D51). */
/*
 * BTHID_ANSWER: the answer to a SET or GET record (docs/bthid.md, 4).
 * data is read only for GET with error 0.
 */
struct bthid_answer {
	uint32_t	sequence;	/* From the record */
	uint32_t	error;		/* 0, or an error number, 1 to ELAST */
	uint32_t	length;		/* Bytes at data */
	uint32_t	reserved;	/* 0 */
	uint64_t	data;		/* Their address */
};
_Static_assert(sizeof(struct bthid_answer) == 24, "bthid_answer is 24 bytes");

#define	BTHID_GET_INFO		_IOR('B', 32, struct bthid_info)
#define	BTHID_CREATE		_IOW('B', 33, struct bthid_create)
/* BTHID_SET_LINK: 1 when the peripheral is connected, 0 when not. */
#define	BTHID_SET_LINK		_IOW('B', 34, uint32_t)
#define	BTHID_ANSWER		_IOW('B', 35, struct bthid_answer)

#endif /* _DEV_HID_BTHID_H_ */
