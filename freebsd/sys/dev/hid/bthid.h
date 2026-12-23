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
#define	BTHID_TIMEOUT_MS	5000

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

/* Group 'B', numbered from 32 (PROVENANCE D51). */
#define	BTHID_GET_INFO		_IOR('B', 32, struct bthid_info)

#endif /* _DEV_HID_BTHID_H_ */
