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
 * HCI values that FreeBSD's <netgraph/bluetooth/include/ng_hci.h> does
 * not name, so that each is defined once here (code review, C1).  Where
 * ng_hci.h has a value, its name is used instead.  Sections are of Core
 * v7.0: commands and events Vol 4 Part E, error codes Vol 1 Part F.
 * The tests keep their own copies on purpose, so that a wrong value here
 * is caught by a test that does not share it.
 */

#ifndef _HCI_CODES_H_
#define	_HCI_CODES_H_

/* Link Control commands (OGF 0x01, 7.1) */
#define	HCI_OCF_PASSKEY_NEG_REPLY	0x002f	/* 7.1.33 */
#define	HCI_OCF_OOB_NEG_REPLY		0x0033	/* 7.1.35 */

/* Controller and Baseband commands (OGF 0x03, 7.3) */
#define	HCI_OCF_WRITE_INQUIRY_MODE	0x0045	/* 7.3.50 */
#define	HCI_OCF_READ_SIMPLE_PAIRING	0x0055	/* 7.3.58 */
#define	HCI_OCF_READ_SC_HOST		0x0079	/* 7.3.91 */

/* Informational Parameters commands (OGF 0x04, 7.4) */
#define	HCI_OCF_READ_LOCAL_EXT_FEATURES	0x0004	/* 7.4.4 */

/* Status Parameters commands (OGF 0x05, 7.5) */
#define	HCI_OCF_READ_ENC_KEY_SIZE	0x0008	/* 7.5.7 */

/* Events (7.7) */
#define	HCI_EVENT_INQUIRY_RESULT_RSSI	0x22	/* 7.7.33 */
#define	HCI_EVENT_EXT_INQUIRY_RESULT	0x2f	/* 7.7.38 */
#define	HCI_EVENT_IO_CAPABILITY_REQ	0x31	/* 7.7.40 */
#define	HCI_EVENT_IO_CAPABILITY_RESP	0x32	/* 7.7.41 */
#define	HCI_EVENT_USER_CONFIRM_REQ	0x33	/* 7.7.42 */
#define	HCI_EVENT_USER_PASSKEY_REQ	0x34	/* 7.7.43 */
#define	HCI_EVENT_REMOTE_OOB_REQ	0x35	/* 7.7.44 */
#define	HCI_EVENT_SIMPLE_PAIRING_COMPL	0x36	/* 7.7.45 */
#define	HCI_EVENT_USER_PASSKEY_NOTIFY	0x3b	/* 7.7.48 */

/* Controller error codes (Vol 1 Part F) */
#define	ERR_AUTH_FAILURE	0x05	/* Authentication Failure, 2.5 */
#define	ERR_KEY_MISSING		0x06	/* PIN or Key Missing, 2.6 */
#define	ERR_MEMORY_FULL		0x07	/* Memory Capacity Exceeded, 2.7 */
#define	ERR_EXISTS		0x0b	/* Connection Already Exists, 2.11 */
#define	ERR_DISALLOWED		0x0c	/* Command Disallowed, 2.12 */
#define	ERR_USER_ENDED		0x13	/* Remote User Terminated
					   Connection, 2.19 */
#define	ERR_NOT_ALLOWED		0x18	/* Pairing Not Allowed, 2.24 */
#define	ERR_UNSPECIFIED		0x1f	/* Unspecified Error, 2.31 */
#define	ERR_MIC_FAILURE		0x3d	/* Connection Terminated due to
					   MIC Failure, 2.58 */

#endif /* !_HCI_CODES_H_ */
