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
 * One adapter's control socket: the raw HCI socket that priv.h's
 * adapter_attach gives.  Only this part reads it (docs/engine.md, rule 8).
 *
 * - Events are checked for their framing and their fixed lengths before
 *   anything reads them, and handed on by kind; a damaged one is dropped
 *   and counted.
 * - Commands go one at a time and are matched to their Command Complete
 *   or Command Status by opcode; the kernel queues them and keeps the
 *   adapter's command credits (ng_hci_raw_rcvdata()).
 * - The LE auto-connect list: the adapter's Filter Accept List, and the
 *   kernel's setting that keeps a background connection on it (K111).
 *
 * Nothing waits for the radio.  Results come as callbacks from
 * hci_input() or hci_timer(), never from inside the call that asked
 * (docs/engine.md, rules 1 and 2), and every request ends exactly once,
 * with ECANCELED if hci_free() comes first (rule 3).  The kernel's
 * auto-connect setting and its connection list are read with ioctls that
 * wait for the kernel's HCI node, never for the radio.
 *
 * Section numbers are those of Bluetooth Core v7.0, Vol 4, Part E.
 */

#ifndef _HCI_H_
#define	_HCI_H_

#include <sys/types.h>
#include <sys/socket.h>

#include <stdbool.h>
#include <stdint.h>

#define	HCI_ADDR_SIZE		6
#define	HCI_QUEUE_MAX		16	/* commands waiting */
#define	HCI_PARAMS_MAX		255	/* a command's parameters */
#define	HCI_CMD_TIMEOUT_MS	10000
#define	HCI_RECONNECT_MAX	32	/* devices in the auto-connect list */
#define	HCI_RETRY_MS		50	/* Command Disallowed: again after */
#define	HCI_RETRIES		20
#define	HCI_RES_AGAIN_MS	5000	/* resolution refused while busy: again after */
#define	HCI_LINKS_MAX		16

/* HCI_LE_Connection_Complete (7.7.65.1). */
struct hci_le_conn {
	uint8_t		status;
	uint16_t	handle;
	uint8_t		role;			/* 0 Central, 1 Peripheral */
	uint8_t		peer_type;		/* 0 public, 1 random */
	uint8_t		peer[HCI_ADDR_SIZE];	/* LSB first */
	uint16_t	interval;		/* 1.25 ms */
	uint16_t	latency;
	uint16_t	timeout;		/* 10 ms */
};

/*
 * One usable report of HCI_LE_Extended_Advertising_Report (7.7.65.13):
 * complete data, an address given.  data points into the event, valid
 * only during the call.
 */
struct hci_ext_adv {
	uint16_t	event_type;		/* bit 0 connectable */
	uint8_t		addr_type;		/* 0 public, 1 random */
	uint8_t		addr[HCI_ADDR_SIZE];	/* LSB first */
	int8_t		rssi;			/* 127: not available */
	const uint8_t	*data;
	size_t		data_len;		/* 0 to 229 */
};

/* An open LE link, from the kernel's connection list. */
struct hci_link {
	uint16_t	handle;
	uint8_t		role;
	uint8_t		peer_type;
	uint8_t		peer[HCI_ADDR_SIZE];
	bool		encrypted;
};

/*
 * A device for the auto-connect list.  One with an IRK and an identity
 * address (public, or random static) also goes on the resolving list
 * (task F5b, D150).
 */
#define	HCI_IRK_SIZE	16

struct hci_device {
	uint8_t		type;			/* 0 public, 1 random */
	uint8_t		addr[HCI_ADDR_SIZE];
	bool		has_irk;
	uint8_t		irk[HCI_IRK_SIZE];
};

/* Encryption_Enabled (7.7.8), and one value of hci.c's own */
#define	HCI_ENC_OFF		0x00
#define	HCI_ENC_E0		0x01	/* E0 on BR/EDR; AES-CCM on LE */
#define	HCI_ENC_AES_CCM		0x02	/* AES-CCM on BR/EDR */
#define	HCI_ENC_REFRESHED	0xff	/* Key Refresh: on, as it was */

struct hci_ops {
	void	(*le_connected)(void *arg, const struct hci_le_conn *c);
	/* HCI_Disconnection_Complete (7.7.5) */
	void	(*disconnected)(void *arg, uint16_t handle, uint8_t status,
		    uint8_t reason);
	/*
	 * HCI_Encryption_Change [v1] (7.7.8), enc its Encryption_Enabled
	 * (HCI_ENC_*, or a reserved value), or Key Refresh [v1] (7.7.39),
	 * enc HCI_ENC_REFRESHED if it succeeded and HCI_ENC_OFF if not
	 */
	void	(*encryption)(void *arg, uint16_t handle, uint8_t status,
		    uint8_t enc);
	/* HCI_LE_Advertising_Report's parameters after the subevent code */
	void	(*adv_report)(void *arg, const uint8_t *p, size_t len);
	/* Any other event asked for with hci_listen(): code, parameters */
	void	(*event)(void *arg, uint8_t code, const uint8_t *p, size_t len);
	/* Each usable report of HCI_LE_Extended_Advertising_Report */
	void	(*ext_adv)(void *arg, const struct hci_ext_adv *r);
};

/*
 * A command's end.  error is 0 when the adapter answered: status is the
 * first return parameter of Command Complete, or Command Status's Status,
 * and ret and len are Command Complete's return parameters (NULL and 0 for
 * Command Status).  Otherwise error is ETIMEDOUT, ECANCELED, EBADMSG (a
 * Command Complete without return parameters) or what send(2) gave.
 */
typedef void	hci_done_cb(void *arg, int error, uint8_t status,
		    const uint8_t *ret, size_t len);

/*
 * The end of hci_reconnect_set(): error 0 and how many devices the adapter
 * took, ENOTSUP when the kernel has no auto-connect (stock modules),
 * ECANCELED when a newer list replaced this one, or an error from a
 * command or an ioctl.
 */
typedef void	hci_reconnect_done_cb(void *arg, int error, size_t added);

struct hci;

/*
 * Takes fd, the raw HCI socket, and sets its event filter. NULL: errno.
 * ops members may be NULL: their events are then not handled.
 */
struct hci	*hci_new(int fd, const struct hci_ops *ops, void *arg);
/*
 * Also lets through the events with these codes, given to ops->event
 * (the Classic engine, task G2a): 0, or an errno from the socket.
 */
int		 hci_listen(struct hci *h, const uint8_t *codes, size_t n);
/*
 * Ends every request with ECANCELED, turns the kernel's auto-connect off
 * (E4a), then closes the socket.
 */
void		 hci_free(struct hci *h);
int		 hci_fd(const struct hci *h);
/* The socket is readable: reads every packet waiting. */
void		 hci_input(struct hci *h);
/* Milliseconds until hci_timer() is due, or -1 if nothing is waiting. */
int		 hci_timeout(const struct hci *h);
void		 hci_timer(struct hci *h);

/*
 * Queues a command: opcode as in 5.4.1, len up to HCI_PARAMS_MAX.
 * Returns 0, EINVAL or ENOBUFS (HCI_QUEUE_MAX waiting).
 */
int		 hci_cmd(struct hci *h, uint16_t opcode, const void *params,
		    size_t len, hci_done_cb *done, void *arg);

/*
 * Whether a scan is running: changes to the resolving list wait for it
 * to end (Core Vol 4 Part E 7.8.38, 7.8.44).
 */
void		 hci_scanning(struct hci *h, bool on);

/*
 * Makes devs, n of them, the auto-connect list: the whole list, replacing
 * the one before.  One already being set is ended with ECANCELED.
 * Returns 0 or EINVAL; the result comes through done.
 */
int		 hci_reconnect_set(struct hci *h, const struct hci_device *devs,
		    size_t n, hci_reconnect_done_cb *done, void *arg);

/*
 * Turns the kernel's extended connections off (ng_hci.h,
 * NGM_HCI_NODE_SET_LE_EXTENDED; task F6c1) and reads the setting back:
 * *known is whether the kernel has it, and so reads LE Enhanced
 * Connection Complete (7.7.65.10).  A stock kernel does not (EINVAL).
 * Returns 0 or another errno.
 */
int		 hci_le_extended(struct hci *h, bool *known);

/*
 * Sets the kernel's extended connections on or off and reads it back into
 * *is_on (task F6c2).  The kernel refuses a change while an LE connection
 * is being initiated, which shows only in what is read back.  0 or an
 * errno.
 */
int		 hci_le_extended_set(struct hci *h, bool on, bool *is_on);

/* The adapter's address, LSB first, from the kernel.  0 or an errno. */
int		 hci_bdaddr(struct hci *h, uint8_t addr[HCI_ADDR_SIZE]);

/*
 * Whether the kernel still has the adapter set up: a Reset clears the
 * node's INITED bit until "hccontrol initialize" (G11).  0 or an errno.
 */
int		 hci_ready(struct hci *h, bool *ready);

/* The open LE links, from the kernel.  Returns 0 or an errno. */
int		 hci_links(struct hci *h, struct hci_link *links, size_t max,
		    size_t *n);

#ifdef HCI_TESTING
/* Command Complete and Command Status events too short to read. */
unsigned	 hci_damaged(const struct hci *h);
extern int	(*hci_ioctl)(int fd, unsigned long req, void *data);
extern int	(*hci_setsockopt)(int fd, int level, int name,
		    const void *val, socklen_t len);
#endif

#endif /* !_HCI_H_ */
