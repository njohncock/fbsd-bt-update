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
 * bthid: Bluetooth input devices for hidbus, driven from a program
 * through /dev/bthid.  See docs/bthid.md in fbsd-bt-update.
 *
 * Each open of /dev/bthid is an instance.  BTHID_CREATE gives it a
 * report descriptor; a kernel thread then adds a bthid device under
 * root, with hidbus below it, and queues a READY record for read(2).
 * The last close deletes the device.  Only that close removes it: a
 * detach from outside, such as "devctl detach", is refused.
 *
 * write(2) carries one input report to hidbus.  Output reports from
 * drivers, such as keyboard LEDs, are queued as OUTPUT records for
 * read(2), with poll(2) and kqueue(2).  Set and get report are questions:
 * a SET or GET record, answered with BTHID_ANSWER, one at a time, each
 * within hw.bthid.timeout_ms.  While the link is down (BTHID_SET_LINK),
 * and from suspend until the drivers have resumed, questions fail at
 * once with ENOTCONN: nobody could answer them.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/cnv.h>
#include <sys/conf.h>
#include <sys/event.h>
#include <sys/fcntl.h>
#include <sys/filio.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/nv.h>
#include <sys/poll.h>
#include <sys/priority.h>
#include <sys/queue.h>
#include <sys/selinfo.h>
#include <sys/sysctl.h>
#include <sys/taskqueue.h>
#include <sys/uio.h>

#include <dev/evdev/input.h>
#include <dev/hid/hid.h>
#include <dev/hid/bthid.h>

#include "hid_if.h"

static MALLOC_DEFINE(M_BTHID, "bthid", "Bluetooth HID instances");

enum bthid_state {
	BTHID_STATE_NEW,	/* Opened, nothing created */
	BTHID_STATE_ATTACHING,	/* BTHID_CREATE done, READY not yet queued */
	BTHID_STATE_READY,	/* hidbus attached */
	BTHID_STATE_FAILED,	/* Attaching failed */
};

/* A record waiting for read(2): the header, then length bytes. */
struct bthid_req {
	TAILQ_ENTRY(bthid_req)	link;
	struct bthid_record	rec;
	uint8_t			*data;	/* rec.length bytes, or NULL */
};
TAILQ_HEAD(bthid_reqs, bthid_req);

/*
 * A question from a driver: set or get report (docs/bthid.md, 5).  It
 * belongs to the thread that asks, which frees it.  The others touch it
 * only with the instance's mtx held, and only while it is bi->q.
 */
struct bthid_question {
	struct bthid_req	req;	/* The SET or GET record */
	bool			read;	/* Taken off the queue by read(2) */
	bool			answered;
	int			error;	/* From the answer */
	uint8_t			*buf;	/* GET: where the report goes */
	hid_size_t		maxlen;	/* GET: its size */
	hid_size_t		actlen;	/* GET: bytes answered */
};

/* One per open of /dev/bthid. */
struct bthid_instance {
	struct mtx		mtx;	/* Protects the fields marked (m) */
	enum bthid_state	state;	/* (m) */
	bool			closing; /* (m) Last close has begun */
	bool			creating; /* (m) BTHID_CREATE is running */
	bool			ready_read; /* (m) READY was returned */
	bool			link_up; /* (m) The peripheral is connected */
	bool			suspended; /* (m) Suspend until resumed */
	device_t		dev;	/* (m) The bthid device, or NULL */

	/*
	 * Records for read(2), in the order they were made.  READY has a
	 * place of its own, so it is never refused (docs/bthid.md, 5).
	 */
	struct bthid_reqs	queue;	/* (m) */
	u_int			nqueued; /* (m) On queue, READY not counted */
	struct bthid_req	ready;	/* (m) */
	struct selinfo		rsel;	/* poll and kqueue; knlist uses mtx */

	/* Questions, one at a time. */
	struct bthid_question	*q;	/* (m) The open question, or NULL */
	bool			q_busy;	/* (m) A question has its turn */
	uint32_t		q_seq;	/* (m) Last sequence number used */
	u_int			users;	/* (m) Threads asking a question */

	/* Set by BTHID_CREATE, then constant. */
	char			name[BTHID_MAX_NAME + 1];
	char			device_id[BTHID_MAX_NAME + 1];
	uint16_t		vendor;
	uint16_t		product;
	uint16_t		version;
	void			*rdesc;
	hid_size_t		rdesc_len;
	hid_size_t		isize;	/* Longest input report, ID included */
	bool			uses_ids; /* Input reports start with an ID */
	bool			out_ids; /* Output reports start with an ID */
	struct taskqueue	*tq;
	struct task		attach_task;

	/* Protected by bthid_global_mtx. */
	LIST_ENTRY(bthid_instance) link; /* On bthid_devices once created */
	bool			listed;
};

/* One per bthid device. */
struct bthid_softc {
	device_t		dev;
	struct bthid_instance	*bi;
	struct hid_device_info	hw;

	/*
	 * Input.  intr_mtx is held while a report is delivered, so that
	 * stopping input waits for one in flight (docs/bthid.md, 8).
	 */
	struct mtx		intr_mtx;
	hid_intr_t		*intr;
	void			*intr_ctx;
	bool			intr_on;
	hid_size_t		rdsize;	/* Write limit, last given to hidbus */
	bool			uses_ids;
};

static d_open_t		bthid_open;
static d_read_t		bthid_read;
static d_write_t	bthid_write;
static d_ioctl_t	bthid_ioctl;
static d_poll_t		bthid_poll;
static d_kqfilter_t	bthid_kqfilter;

static struct cdevsw bthid_cdevsw = {
	.d_version =	D_VERSION,
	.d_open =	bthid_open,
	.d_read =	bthid_read,
	.d_write =	bthid_write,
	.d_ioctl =	bthid_ioctl,
	.d_poll =	bthid_poll,
	.d_kqfilter =	bthid_kqfilter,
	.d_name =	"bthid",
};

static int	bthid_kqread(struct knote *kn, long hint);
static void	bthid_kqdetach(struct knote *kn);

static const struct filterops bthid_filterops_read = {
	.f_isfd =	1,
	.f_detach =	bthid_kqdetach,
	.f_event =	bthid_kqread,
	.f_copy =	knote_triv_copy,
};

static struct cdev *bthid_cdev;

/*
 * Global state.  The lock order is bthid_global_mtx, then an
 * instance's mtx.  Neither is held while taking the bus topology lock
 * (Giant); bthid_detach() takes an instance's mtx below it.
 */
static struct mtx bthid_global_mtx;
static u_int bthid_instances;		/* Open instances */
static u_int bthid_ndevices;		/* Instances on bthid_devices */
static bool bthid_unloading;
static LIST_HEAD(, bthid_instance) bthid_devices =
    LIST_HEAD_INITIALIZER(bthid_devices);

static SYSCTL_NODE(_hw, OID_AUTO, bthid, CTLFLAG_RD | CTLFLAG_MPSAFE, 0,
    "Bluetooth HID devices made by a program");

static u_int bthid_max_devices = BTHID_MAX_DEVICES;
SYSCTL_UINT(_hw_bthid, OID_AUTO, max_devices, CTLFLAG_RWTUN,
    &bthid_max_devices, 0, "Most devices that can exist at once");
SYSCTL_UINT(_hw_bthid, OID_AUTO, devices, CTLFLAG_RD,
    &bthid_ndevices, 0, "Devices that exist now");

/*
 * Time to answer a question.  The default is usbhid's (K29); it is a
 * setting until answers from real devices have been measured (D59).
 */
#define	BTHID_TIMEOUT_MIN	100
#define	BTHID_TIMEOUT_MAX	60000
static u_int bthid_timeout_ms = BTHID_TIMEOUT_MS;

static int
bthid_sysctl_timeout(SYSCTL_HANDLER_ARGS)
{
	u_int val;
	int error;

	val = atomic_load_int(&bthid_timeout_ms);
	error = sysctl_handle_int(oidp, &val, 0, req);
	if (error != 0 || req->newptr == NULL)
		return (error);
	if (val < BTHID_TIMEOUT_MIN || val > BTHID_TIMEOUT_MAX)
		return (EINVAL);
	atomic_store_int(&bthid_timeout_ms, val);
	return (0);
}
SYSCTL_PROC(_hw_bthid, OID_AUTO, timeout_ms,
    CTLTYPE_UINT | CTLFLAG_RWTUN | CTLFLAG_MPSAFE, NULL, 0,
    bthid_sysctl_timeout, "IU",
    "Milliseconds a driver waits for an answer (100 to 60000)");

/* A copy of a string from a program, safe to print. */
static void
bthid_printable(char *dst, const char *src, size_t size)
{
	size_t i;

	for (i = 0; i + 1 < size && src[i] != '\0'; i++)
		dst[i] = (src[i] >= 0x20 && src[i] < 0x7f) ? src[i] : '?';
	dst[i] = '\0';
}

/*
 * Tells read(2), poll(2) and kqueue(2) that a record waits.  Called with
 * the instance's mtx held.
 */
static void
bthid_notify(struct bthid_instance *bi)
{
	mtx_assert(&bi->mtx, MA_OWNED);
	wakeup(bi);
	selwakeuppri(&bi->rsel, PZERO);
	KNOTE_LOCKED(&bi->rsel.si_note, 0);
}

/*
 * A thread leaves a method that the closing instance must wait for.
 * Called with the instance's mtx held.
 */
static void
bthid_leave(struct bthid_instance *bi)
{
	mtx_assert(&bi->mtx, MA_OWNED);
	KASSERT(bi->users > 0, ("bthid: users underflow"));
	if (--bi->users == 0 && bi->closing)
		wakeup(&bi->users);
}

/* Whether a question could be answered now (docs/bthid.md, 6 and 7). */
static bool
bthid_can_ask(struct bthid_instance *bi)
{
	mtx_assert(&bi->mtx, MA_OWNED);
	return (bi->link_up && !bi->suspended);
}

/*
 * Ends the open question and those waiting their turn: closing, the link
 * gone, or suspend.  Called with the instance's mtx held.
 */
static void
bthid_wake_questions(struct bthid_instance *bi)
{
	mtx_assert(&bi->mtx, MA_OWNED);
	if (bi->q != NULL)
		wakeup(bi->q);
	wakeup(&bi->q_busy);
}

/* Frees the records still queued; READY is part of the instance. */
static void
bthid_free_queue(struct bthid_instance *bi)
{
	struct bthid_req *req;

	while ((req = TAILQ_FIRST(&bi->queue)) != NULL) {
		TAILQ_REMOVE(&bi->queue, req, link);
		if (req != &bi->ready)
			free(req, M_BTHID);
	}
	bi->nqueued = 0;
}

/*
 * Newbus: the bthid device under root.
 */

static int
bthid_probe(device_t dev)
{
	struct bthid_instance *bi = device_get_ivars(dev);
	char desc[BTHID_MAX_NAME + 1];

	/* Only devices that bthid_attach_task() added, by that name. */
	if (bi == NULL || device_get_name(dev) == NULL ||
	    strcmp(device_get_name(dev), "bthid") != 0)
		return (ENXIO);

	bthid_printable(desc, bi->name, sizeof(desc));
	device_set_desc_copy(dev, desc);
	return (BUS_PROBE_DEFAULT);
}

static int
bthid_attach(device_t dev)
{
	struct bthid_softc *sc = device_get_softc(dev);
	struct bthid_instance *bi = device_get_ivars(dev);
	char id[BTHID_MAX_NAME + 1];
	device_t child;

	sc->dev = dev;
	sc->bi = bi;
	mtx_init(&sc->intr_mtx, "bthid intr", NULL, MTX_DEF);

	/* The drivers below and evdev show it: printable too (D131). */
	bthid_printable(sc->hw.name, bi->name, sizeof(sc->hw.name));
	strlcpy(sc->hw.serial, bi->device_id, sizeof(sc->hw.serial));
	sc->hw.idBus = BUS_BLUETOOTH;
	sc->hw.idVendor = bi->vendor;
	sc->hw.idProduct = bi->product;
	sc->hw.idVersion = bi->version;
	sc->hw.rdescsize = bi->rdesc_len;
	sc->rdsize = MIN(bi->isize, BTHID_MAX_REPORT);
	sc->uses_ids = bi->uses_ids;

	bthid_printable(id, bi->device_id, sizeof(id));
	device_printf(dev, "device ID %s, vendor 0x%04x, product 0x%04x\n",
	    id, bi->vendor, bi->product);

	child = device_add_child(dev, "hidbus", DEVICE_UNIT_ANY);
	if (child == NULL) {
		mtx_destroy(&sc->intr_mtx);
		return (ENOMEM);
	}
	device_set_ivars(child, &sc->hw);
	bus_attach_children(dev);

	/* READY with 0 promises that hidbus attached (docs/bthid.md). */
	if (!device_is_attached(child)) {
		device_delete_children(dev);
		mtx_destroy(&sc->intr_mtx);
		return (ENXIO);
	}
	return (0);
}

static int
bthid_detach(device_t dev)
{
	struct bthid_softc *sc = device_get_softc(dev);
	struct bthid_instance *bi = sc->bi;
	int error;

	/* Only the last close of /dev/bthid removes the device. */
	mtx_lock(&bi->mtx);
	if (!bi->closing) {
		mtx_unlock(&bi->mtx);
		return (EBUSY);
	}
	mtx_unlock(&bi->mtx);

	error = bus_generic_detach(dev);
	if (error != 0)
		return (error);

	mtx_destroy(&sc->intr_mtx);
	return (0);
}

/*
 * hid_if methods, called by hidbus.
 */

static void
bthid_intr_setup(device_t dev, device_t child __unused, hid_intr_t intr,
    void *context, struct hid_rdesc_info *rdesc)
{
	struct bthid_softc *sc = device_get_softc(dev);

	/* A NULL callback only asks whether polling works: change nothing. */
	if (intr == NULL)
		return;

	/*
	 * The longest input report is the limit for write(2), so that
	 * hidraw's copy into slots of rdsize bytes cannot overflow
	 * (docs/bthid.md, section 4).  A driver that replaces the
	 * descriptor sets up again, with new sizes.
	 */
	rdesc->rdsize = MIN(rdesc->isize, BTHID_MAX_REPORT);
	rdesc->wrsize = BTHID_MAX_REPORT;
	rdesc->grsize = BTHID_MAX_REPORT;
	rdesc->srsize = BTHID_MAX_REPORT;

	mtx_lock(&sc->intr_mtx);
	sc->intr = intr;
	sc->intr_ctx = context;
	sc->intr_on = false;
	sc->rdsize = rdesc->rdsize;
	sc->uses_ids = rdesc->iid != 0;
	mtx_unlock(&sc->intr_mtx);
}

static void
bthid_intr_unsetup(device_t dev, device_t child __unused)
{
	struct bthid_softc *sc = device_get_softc(dev);

	mtx_lock(&sc->intr_mtx);
	sc->intr = NULL;
	sc->intr_ctx = NULL;
	sc->intr_on = false;
	mtx_unlock(&sc->intr_mtx);
}

static int
bthid_intr_start(device_t dev, device_t child __unused)
{
	struct bthid_softc *sc = device_get_softc(dev);

	mtx_lock(&sc->intr_mtx);
	sc->intr_on = true;
	mtx_unlock(&sc->intr_mtx);
	return (0);
}

static int
bthid_intr_stop(device_t dev, device_t child __unused)
{
	struct bthid_softc *sc = device_get_softc(dev);

	mtx_lock(&sc->intr_mtx);
	sc->intr_on = false;
	mtx_unlock(&sc->intr_mtx);
	return (0);
}

static void
bthid_intr_poll(device_t dev __unused, device_t child __unused)
{
	/* No program runs when polling is needed (docs/bthid.md, 9). */
}

/*
 * An output report from a driver, such as hkbd setting its LEDs.  It is
 * queued as an OUTPUT record and never waits (docs/bthid.md, 5): the
 * callers may hold locks, so the memory is taken without sleeping.
 */
static int
bthid_hid_write(device_t dev, device_t child __unused, const void *data,
    hid_size_t len)
{
	struct bthid_softc *sc = device_get_softc(dev);
	struct bthid_instance *bi = sc->bi;
	struct bthid_req *req;
	int error;

	if (len == 0)
		return (EINVAL);
	if (len > BTHID_MAX_REPORT)
		return (EMSGSIZE);

	req = malloc(sizeof(*req) + len, M_BTHID, M_NOWAIT | M_ZERO);
	if (req == NULL)
		return (ENOMEM);
	req->data = (uint8_t *)(req + 1);
	memcpy(req->data, data, len);
	req->rec.operation = BTHID_OP_OUTPUT;
	req->rec.report_type = HID_OUTPUT_REPORT;
	req->rec.report_id = bi->out_ids ? req->data[0] : 0;
	req->rec.length = len;

	mtx_lock(&bi->mtx);
	if (bi->closing) {
		error = ENXIO;
	} else if (bi->nqueued >= BTHID_QUEUE_LENGTH) {
		error = ENOBUFS;
	} else {
		TAILQ_INSERT_TAIL(&bi->queue, req, link);
		bi->nqueued++;
		bthid_notify(bi);
		req = NULL;
		error = 0;
	}
	mtx_unlock(&bi->mtx);

	free(req, M_BTHID);
	return (error);
}

/*
 * Asks the program a question and waits for the answer: the driver's
 * set_report or get_report (docs/bthid.md, 5).  Callers may sleep, as
 * with usbhid.  One question at a time; waiting one's turn is not
 * timed, but each question ahead ends within the timeout.  A driver
 * that holds Giant, such as hmt while attaching, gives it up while
 * sleeping, and takes it back before the instance's mtx.
 */
static int
bthid_ask(struct bthid_instance *bi, uint8_t op, uint8_t type, uint8_t id,
    const void *data, hid_size_t len, void *buf, hid_size_t maxlen,
    hid_size_t *actlen)
{
	struct bthid_question *q;
	sbintime_t end, now;
	u_int timeout;
	int error;

	timeout = atomic_load_int(&bthid_timeout_ms);
	q = malloc(sizeof(*q) + len, M_BTHID, M_WAITOK | M_ZERO);
	q->req.rec.operation = op;
	q->req.rec.report_type = type;
	q->req.rec.report_id = id;
	if (len > 0) {
		q->req.data = (uint8_t *)(q + 1);
		memcpy(q->req.data, data, len);
		q->req.rec.length = len;
	}
	q->buf = buf;
	q->maxlen = maxlen;
	q->req.rec.value = maxlen;

	mtx_lock(&bi->mtx);
	bi->users++;
	while (bi->q_busy && !bi->closing && bthid_can_ask(bi))
		mtx_sleep(&bi->q_busy, &bi->mtx, 0, "bthidtn", 0);
	if (bi->closing || !bthid_can_ask(bi)) {
		error = bi->closing ? ENXIO : ENOTCONN;
		bthid_leave(bi);
		mtx_unlock(&bi->mtx);
		free(q, M_BTHID);
		return (error);
	}
	bi->q_busy = true;

	/* Numbers go up by one and skip 0. */
	if (++bi->q_seq == 0)
		bi->q_seq = 1;
	q->req.rec.sequence = bi->q_seq;
	bi->q = q;
	TAILQ_INSERT_TAIL(&bi->queue, &q->req, link);
	bthid_notify(bi);

	/* The clock starts now, when the question is queued. */
	end = getsbinuptime() + SBT_1MS * timeout;
	error = ETIMEDOUT;
	while (!q->answered && !bi->closing && bthid_can_ask(bi)) {
		now = getsbinuptime();
		if (now >= end)
			break;
		(void)msleep_sbt(q, &bi->mtx, 0, "bthidq", end - now, 0, 0);
	}
	if (q->answered) {
		error = q->error;
		if (error == 0 && actlen != NULL)
			*actlen = q->actlen;
	} else if (bi->closing) {
		error = ENXIO;
	} else if (!bthid_can_ask(bi)) {
		error = ENOTCONN;
	}

	/* If it was never read, it is removed. */
	if (!q->read)
		TAILQ_REMOVE(&bi->queue, &q->req, link);
	bi->q = NULL;
	bi->q_busy = false;
	wakeup(&bi->q_busy);
	bthid_leave(bi);
	mtx_unlock(&bi->mtx);

	free(q, M_BTHID);
	return (error);
}

static int
bthid_hid_get_report(device_t dev, device_t child __unused, void *data,
    hid_size_t maxlen, hid_size_t *actlen, uint8_t type, uint8_t id)
{
	struct bthid_softc *sc = device_get_softc(dev);

	if (maxlen == 0)
		return (EINVAL);
	if (maxlen > BTHID_MAX_REPORT)
		return (EMSGSIZE);
	return (bthid_ask(sc->bi, BTHID_OP_GET, type, id, NULL, 0, data,
	    maxlen, actlen));
}

static int
bthid_hid_set_report(device_t dev, device_t child __unused, const void *data,
    hid_size_t len, uint8_t type, uint8_t id)
{
	struct bthid_softc *sc = device_get_softc(dev);

	if (len == 0)
		return (EINVAL);
	if (len > BTHID_MAX_REPORT)
		return (EMSGSIZE);
	return (bthid_ask(sc->bi, BTHID_OP_SET, type, id, data, len, NULL, 0,
	    NULL));
}

/*
 * Suspend and resume (docs/bthid.md, 7).  Programs are stopped before
 * devices suspend and started after they resume (K31), so from here
 * until the drivers below have resumed, questions fail at once.  The
 * drivers are told, so that hkbd clears held keys and hconf can try to
 * set the touchpad's mode again.
 */
static int
bthid_suspend(device_t dev)
{
	struct bthid_softc *sc = device_get_softc(dev);
	struct bthid_instance *bi = sc->bi;
	int error;

	mtx_lock(&bi->mtx);
	bi->suspended = true;
	bthid_wake_questions(bi);
	mtx_unlock(&bi->mtx);

	error = bus_generic_suspend(dev);
	if (error != 0) {
		mtx_lock(&bi->mtx);
		bi->suspended = false;
		mtx_unlock(&bi->mtx);
	}
	return (error);
}

static int
bthid_resume(device_t dev)
{
	struct bthid_softc *sc = device_get_softc(dev);
	struct bthid_instance *bi = sc->bi;

	(void)bus_generic_resume(dev);

	mtx_lock(&bi->mtx);
	bi->suspended = false;
	mtx_unlock(&bi->mtx);
	return (0);
}

static int
bthid_get_rdesc(device_t dev, device_t child __unused, void *data,
    hid_size_t len)
{
	struct bthid_softc *sc = device_get_softc(dev);
	struct bthid_instance *bi = sc->bi;

	if (len < bi->rdesc_len)
		return (EMSGSIZE);
	memcpy(data, bi->rdesc, bi->rdesc_len);
	if (len > bi->rdesc_len)
		memset((char *)data + bi->rdesc_len, 0, len - bi->rdesc_len);
	return (0);
}

static device_method_t bthid_methods[] = {
	DEVMETHOD(device_probe,		bthid_probe),
	DEVMETHOD(device_attach,	bthid_attach),
	DEVMETHOD(device_detach,	bthid_detach),
	DEVMETHOD(device_suspend,	bthid_suspend),
	DEVMETHOD(device_resume,	bthid_resume),

	DEVMETHOD(hid_intr_setup,	bthid_intr_setup),
	DEVMETHOD(hid_intr_unsetup,	bthid_intr_unsetup),
	DEVMETHOD(hid_intr_start,	bthid_intr_start),
	DEVMETHOD(hid_intr_stop,	bthid_intr_stop),
	DEVMETHOD(hid_intr_poll,	bthid_intr_poll),
	DEVMETHOD(hid_get_rdesc,	bthid_get_rdesc),
	DEVMETHOD(hid_write,		bthid_hid_write),
	DEVMETHOD(hid_get_report,	bthid_hid_get_report),
	DEVMETHOD(hid_set_report,	bthid_hid_set_report),

	DEVMETHOD_END
};

static driver_t bthid_driver = {
	"bthid",
	bthid_methods,
	sizeof(struct bthid_softc),
};

/*
 * Attaching, on the instance's own thread, so that BTHID_CREATE
 * returns at once and one slow device does not delay another.
 */
static void
bthid_attach_task(void *arg, int pending __unused)
{
	struct bthid_instance *bi = arg;
	device_t dev = NULL;
	bool closing;
	int error;

	mtx_lock(&bi->mtx);
	closing = bi->closing;
	mtx_unlock(&bi->mtx);

	if (closing) {
		error = ENXIO;
	} else {
		bus_topo_lock();
		dev = device_add_child(root_bus, "bthid", DEVICE_UNIT_ANY);
		if (dev == NULL) {
			error = ENOMEM;
		} else {
			device_set_ivars(dev, bi);
			error = device_probe_and_attach(dev);
			if (error != 0) {
				device_delete_child(root_bus, dev);
				dev = NULL;
			}
		}
		bus_topo_unlock();
	}

	/* READY goes after any records the drivers queued while attaching. */
	mtx_lock(&bi->mtx);
	bi->dev = dev;
	bi->state = error == 0 ? BTHID_STATE_READY : BTHID_STATE_FAILED;
	bi->ready.rec.operation = BTHID_OP_READY;
	bi->ready.rec.value = error;
	TAILQ_INSERT_TAIL(&bi->queue, &bi->ready, link);
	bthid_notify(bi);
	mtx_unlock(&bi->mtx);
}

/*
 * The character device /dev/bthid.
 */

static void
bthid_dtor(void *data)
{
	struct bthid_instance *bi = data;
	device_t dev;
	int error;

	/*
	 * 1. Mark the instance as closing.  An open question, and those
	 * waiting their turn, end at once with ENXIO.
	 */
	mtx_lock(&bi->mtx);
	bi->closing = true;
	bthid_wake_questions(bi);
	mtx_unlock(&bi->mtx);

	/* 2. Wait for attaching to finish; this also ends its thread. */
	if (bi->tq != NULL) {
		taskqueue_drain(bi->tq, &bi->attach_task);
		taskqueue_free(bi->tq);
	}

	/* 3. Delete the device, which also removes hidbus and drivers. */
	mtx_lock(&bi->mtx);
	dev = bi->dev;
	bi->dev = NULL;
	mtx_unlock(&bi->mtx);
	if (dev != NULL) {
		bus_topo_lock();
		error = device_delete_child(root_bus, dev);
		if (error != 0)
			device_printf(dev, "could not be deleted (error %d); "
			    "kept until restart\n", error);
		bus_topo_unlock();
		if (error != 0) {
			/*
			 * The device still points at the instance, so it is
			 * never freed, and it stays counted, so that the
			 * module cannot be unloaded beneath the device.
			 */
			return;
		}
	}

	/*
	 * Wait for any thread still in a question: woken in step 1, it
	 * may not have run yet, and it uses the instance.
	 */
	mtx_lock(&bi->mtx);
	while (bi->users > 0)
		mtx_sleep(&bi->users, &bi->mtx, 0, "bthidcl", 0);
	mtx_unlock(&bi->mtx);

	/* 4. Free the instance. */
	mtx_lock(&bthid_global_mtx);
	if (bi->listed) {
		LIST_REMOVE(bi, link);
		bthid_ndevices--;
	}
	KASSERT(bthid_instances > 0, ("bthid: instance count underflow"));
	bthid_instances--;
	mtx_unlock(&bthid_global_mtx);

	bthid_free_queue(bi);
	knlist_clear(&bi->rsel.si_note, 0);
	seldrain(&bi->rsel);
	knlist_destroy(&bi->rsel.si_note);
	free(bi->rdesc, M_BTHID);
	mtx_destroy(&bi->mtx);
	free(bi, M_BTHID);
}

static int
bthid_open(struct cdev *dev __unused, int oflags __unused,
    int devtype __unused, struct thread *td __unused)
{
	struct bthid_instance *bi;
	int error;

	mtx_lock(&bthid_global_mtx);
	if (bthid_unloading) {
		mtx_unlock(&bthid_global_mtx);
		return (ENXIO);
	}
	bthid_instances++;
	mtx_unlock(&bthid_global_mtx);

	bi = malloc(sizeof(*bi), M_BTHID, M_WAITOK | M_ZERO);
	mtx_init(&bi->mtx, "bthid instance", NULL, MTX_DEF);
	bi->state = BTHID_STATE_NEW;
	bi->link_up = true;	/* The link starts out as connected */
	TAILQ_INIT(&bi->queue);
	knlist_init_mtx(&bi->rsel.si_note, &bi->mtx);
	TASK_INIT(&bi->attach_task, 0, bthid_attach_task, bi);

	error = devfs_set_cdevpriv(bi, bthid_dtor);
	if (error != 0) {
		/* The destructor was not set, so undo its work here. */
		knlist_destroy(&bi->rsel.si_note);
		mtx_destroy(&bi->mtx);
		free(bi, M_BTHID);
		mtx_lock(&bthid_global_mtx);
		bthid_instances--;
		mtx_unlock(&bthid_global_mtx);
	}
	return (error);
}

/* Whether read(2) would return at once with an error: Failed, READY read. */
static bool
bthid_read_ends(struct bthid_instance *bi)
{
	mtx_assert(&bi->mtx, MA_OWNED);
	return (bi->state == BTHID_STATE_FAILED && bi->ready_read &&
	    TAILQ_EMPTY(&bi->queue));
}

/*
 * One record per call (docs/bthid.md, section 4).  The record is copied
 * to a buffer of our own while the lock is held: a question belongs to
 * the driver that asks, which may give up and free it at any moment.
 */
static int
bthid_read(struct cdev *dev __unused, struct uio *uio, int ioflag)
{
	struct bthid_instance *bi;
	struct bthid_question *q;
	struct bthid_req *req;
	uint8_t *buf;
	uint32_t seq;
	size_t len;
	int error;

	error = devfs_get_cdevpriv((void **)&bi);
	if (error != 0)
		return (error);

	buf = malloc(BTHID_MAX_RECORD, M_BTHID, M_WAITOK);
	mtx_lock(&bi->mtx);
	if (bi->state == BTHID_STATE_NEW) {
		error = EINVAL;
		goto unlock;
	}
	while ((req = TAILQ_FIRST(&bi->queue)) == NULL) {
		if (bthid_read_ends(bi)) {
			error = ENXIO;
			goto unlock;
		}
		if ((ioflag & O_NONBLOCK) != 0) {
			error = EAGAIN;
			goto unlock;
		}
		error = mtx_sleep(bi, &bi->mtx, PCATCH, "bthidrd", 0);
		if (error != 0)
			goto unlock;
	}

	/* If the buffer is too small, the record stays. */
	len = sizeof(req->rec) + req->rec.length;
	if (uio->uio_resid < (ssize_t)len) {
		error = EMSGSIZE;
		goto unlock;
	}
	memcpy(buf, &req->rec, sizeof(req->rec));
	if (req->rec.length > 0)
		memcpy(buf + sizeof(req->rec), req->data, req->rec.length);
	TAILQ_REMOVE(&bi->queue, req, link);
	q = bi->q != NULL && req == &bi->q->req ? bi->q : NULL;
	seq = req->rec.sequence;
	if (q != NULL)
		q->read = true;	/* Now it can be answered */
	else if (req == &bi->ready)
		bi->ready_read = true;
	else
		bi->nqueued--;
	mtx_unlock(&bi->mtx);

	error = uiomove(buf, len, uio);

	if (error != 0) {
		/* Put it back in front, so that nothing is lost. */
		mtx_lock(&bi->mtx);
		if (q != NULL) {
			/* Unless the driver has given up meanwhile. */
			if (bi->q == q && q->req.rec.sequence == seq &&
			    !q->answered) {
				q->read = false;
				TAILQ_INSERT_HEAD(&bi->queue, req, link);
			}
		} else {
			TAILQ_INSERT_HEAD(&bi->queue, req, link);
			if (req == &bi->ready)
				bi->ready_read = false;
			else
				bi->nqueued++;
		}
		mtx_unlock(&bi->mtx);
	} else if (q == NULL && req != &bi->ready) {
		free(req, M_BTHID);
	}
	free(buf, M_BTHID);
	return (error);

unlock:
	mtx_unlock(&bi->mtx);
	free(buf, M_BTHID);
	return (error);
}

/*
 * poll(2) and select(2): readable when a record waits, or when read(2)
 * would end with ENXIO.  write(2) never waits.
 */
static int
bthid_poll(struct cdev *dev __unused, int events, struct thread *td)
{
	struct bthid_instance *bi;
	int revents = 0;

	if (devfs_get_cdevpriv((void **)&bi) != 0)
		return (POLLNVAL);

	revents |= events & (POLLOUT | POLLWRNORM);
	if ((events & (POLLIN | POLLRDNORM)) != 0) {
		mtx_lock(&bi->mtx);
		if (!TAILQ_EMPTY(&bi->queue))
			revents |= events & (POLLIN | POLLRDNORM);
		else if (bthid_read_ends(bi))
			revents |= (events & (POLLIN | POLLRDNORM)) | POLLHUP;
		else
			selrecord(td, &bi->rsel);
		mtx_unlock(&bi->mtx);
	}
	return (revents);
}

/* kqueue(2): EVFILT_READ only, as hidraw and uinput do. */
static int
bthid_kqfilter(struct cdev *dev __unused, struct knote *kn)
{
	struct bthid_instance *bi;
	int error;

	error = devfs_get_cdevpriv((void **)&bi);
	if (error != 0)
		return (error);
	if (kn->kn_filter != EVFILT_READ)
		return (EINVAL);
	kn->kn_fop = &bthid_filterops_read;
	kn->kn_hook = bi;
	knlist_add(&bi->rsel.si_note, kn, 0);
	return (0);
}

/* kn_data is the size of the next record; Failed reports EV_EOF. */
static int
bthid_kqread(struct knote *kn, long hint __unused)
{
	struct bthid_instance *bi = kn->kn_hook;
	struct bthid_req *req;

	mtx_assert(&bi->mtx, MA_OWNED);
	req = TAILQ_FIRST(&bi->queue);
	if (req != NULL) {
		kn->kn_data = sizeof(req->rec) + req->rec.length;
		return (1);
	}
	if (bthid_read_ends(bi)) {
		kn->kn_flags |= EV_EOF;
		kn->kn_data = 0;
		return (1);
	}
	return (0);
}

static void
bthid_kqdetach(struct knote *kn)
{
	struct bthid_instance *bi = kn->kn_hook;

	knlist_remove(&bi->rsel.si_note, kn, 0);
}

/*
 * One input report per call (docs/bthid.md, section 4).  It never
 * waits: before a driver has started input, the report is dropped.
 */
static int
bthid_write(struct cdev *dev __unused, struct uio *uio, int ioflag __unused)
{
	struct bthid_instance *bi;
	struct bthid_softc *sc;
	uint8_t small[64], *buf;
	hid_size_t limit;
	size_t len;
	bool uses_ids;
	int error;

	error = devfs_get_cdevpriv((void **)&bi);
	if (error != 0)
		return (error);

	mtx_lock(&bi->mtx);
	switch (bi->state) {
	case BTHID_STATE_NEW:
		error = EINVAL;
		break;
	case BTHID_STATE_FAILED:
		error = ENXIO;
		break;
	default:
		break;
	}
	mtx_unlock(&bi->mtx);
	if (error != 0)
		return (error);

	len = uio->uio_resid;
	if (len == 0)
		return (EINVAL);
	if (len > BTHID_MAX_REPORT)
		return (EMSGSIZE);

	/* Copy from the program before taking a lock. */
	buf = len <= sizeof(small) ? small : malloc(len, M_BTHID, M_WAITOK);
	error = uiomove(buf, len, uio);
	if (error != 0)
		goto out;

	/*
	 * While attaching, the device may not exist yet: check against the
	 * descriptor as given, and drop the report.  The device cannot go
	 * away during this call, since only the last close deletes it.
	 */
	mtx_lock(&bi->mtx);
	sc = bi->dev != NULL ? device_get_softc(bi->dev) : NULL;
	mtx_unlock(&bi->mtx);

	if (sc == NULL) {
		limit = MIN(bi->isize, BTHID_MAX_REPORT);
		uses_ids = bi->uses_ids;
		if (uses_ids && buf[0] == 0)
			error = EINVAL;
		else if (len > limit)
			error = EMSGSIZE;
		goto out;
	}

	mtx_lock(&sc->intr_mtx);
	if (sc->uses_ids && buf[0] == 0)
		error = EINVAL;
	else if (len > sc->rdsize)
		error = EMSGSIZE;
	else if (sc->intr != NULL && sc->intr_on)
		sc->intr(sc->intr_ctx, buf, len);
	mtx_unlock(&sc->intr_mtx);

out:
	if (buf != small)
		free(buf, M_BTHID);
	return (error);
}

/* Checks the nvlist of BTHID_CREATE and copies it into the instance. */
static int
bthid_parse_create(nvlist_t *nvl, struct bthid_instance *bi)
{
	const char *key, *s;
	const void *desc;
	void *cookie;
	uint64_t n;
	size_t len;
	uint8_t id;
	int type;

	cookie = NULL;
	while ((key = nvlist_next(nvl, &type, &cookie)) != NULL) {
		if (strcmp(key, BTHID_KEY_NAME) == 0 ||
		    strcmp(key, BTHID_KEY_DEVICE_ID) == 0) {
			if (type != NV_TYPE_STRING)
				return (EINVAL);
		} else if (strcmp(key, BTHID_KEY_DESCRIPTOR) == 0) {
			if (type != NV_TYPE_BINARY)
				return (EINVAL);
		} else if (strcmp(key, BTHID_KEY_VENDOR) == 0 ||
		    strcmp(key, BTHID_KEY_PRODUCT) == 0 ||
		    strcmp(key, BTHID_KEY_VERSION) == 0) {
			if (type != NV_TYPE_NUMBER)
				return (EINVAL);
			if (cnvlist_get_number(cookie) > UINT16_MAX)
				return (EINVAL);
		} else {
			/* An unknown key is refused. */
			return (EINVAL);
		}
	}

	if (!nvlist_exists_string(nvl, BTHID_KEY_NAME) ||
	    !nvlist_exists_string(nvl, BTHID_KEY_DEVICE_ID) ||
	    !nvlist_exists_binary(nvl, BTHID_KEY_DESCRIPTOR))
		return (EINVAL);

	s = nvlist_get_string(nvl, BTHID_KEY_NAME);
	len = strlen(s);
	if (len == 0 || len > BTHID_MAX_NAME)
		return (EINVAL);
	strlcpy(bi->name, s, sizeof(bi->name));

	s = nvlist_get_string(nvl, BTHID_KEY_DEVICE_ID);
	len = strlen(s);
	if (len == 0 || len > BTHID_MAX_NAME)
		return (EINVAL);
	strlcpy(bi->device_id, s, sizeof(bi->device_id));

	desc = nvlist_get_binary(nvl, BTHID_KEY_DESCRIPTOR, &len);
	if (len == 0)
		return (EINVAL);
	if (len > BTHID_MAX_DESCRIPTOR)
		return (E2BIG);
	bi->rdesc = malloc(len, M_BTHID, M_WAITOK);
	memcpy(bi->rdesc, desc, len);
	bi->rdesc_len = len;
	bi->isize = hid_report_size_max(bi->rdesc, len, hid_input, &id);
	bi->uses_ids = id != 0;
	(void)hid_report_size_max(bi->rdesc, len, hid_output, &id);
	bi->out_ids = id != 0;

	n = nvlist_exists_number(nvl, BTHID_KEY_VENDOR) ?
	    nvlist_get_number(nvl, BTHID_KEY_VENDOR) : 0;
	bi->vendor = n;
	n = nvlist_exists_number(nvl, BTHID_KEY_PRODUCT) ?
	    nvlist_get_number(nvl, BTHID_KEY_PRODUCT) : 0;
	bi->product = n;
	n = nvlist_exists_number(nvl, BTHID_KEY_VERSION) ?
	    nvlist_get_number(nvl, BTHID_KEY_VERSION) : 0;
	bi->version = n;
	return (0);
}

static int
bthid_create(struct bthid_instance *bi, const struct bthid_create *bc)
{
	struct bthid_instance *other;
	nvlist_t *nvl;
	void *packed;
	int error;

	if (bc->version != BTHID_VERSION)
		return (EPROTONOSUPPORT);
	if (bc->length == 0)
		return (EINVAL);
	if (bc->length > BTHID_MAX_NVLIST)
		return (E2BIG);

	/* Only once per instance, and one call at a time. */
	mtx_lock(&bi->mtx);
	if (bi->state != BTHID_STATE_NEW || bi->creating) {
		mtx_unlock(&bi->mtx);
		return (EBUSY);
	}
	bi->creating = true;
	mtx_unlock(&bi->mtx);

	/* Copy everything from the program before taking a lock. */
	packed = malloc(bc->length, M_BTHID, M_WAITOK);
	error = copyin((const void *)(uintptr_t)bc->data, packed, bc->length);
	if (error != 0) {
		free(packed, M_BTHID);
		goto fail;
	}
	nvl = nvlist_unpack(packed, bc->length, 0);
	free(packed, M_BTHID);
	if (nvl == NULL) {
		error = EINVAL;
		goto fail;
	}
	error = bthid_parse_create(nvl, bi);
	nvlist_destroy(nvl);
	if (error != 0)
		goto fail;

	/* While creating is set, nothing else touches tq or the config. */
	bi->tq = taskqueue_create("bthid", M_WAITOK, taskqueue_thread_enqueue,
	    &bi->tq);
	error = taskqueue_start_threads(&bi->tq, 1, PWAIT, "bthid attach");
	if (error != 0)
		goto fail;

	mtx_lock(&bthid_global_mtx);
	if (bthid_ndevices >= bthid_max_devices) {
		error = ENOSPC;
	} else {
		LIST_FOREACH(other, &bthid_devices, link) {
			if (strcmp(other->device_id, bi->device_id) == 0) {
				error = EEXIST;
				break;
			}
		}
	}
	if (error == 0) {
		LIST_INSERT_HEAD(&bthid_devices, bi, link);
		bi->listed = true;
		bthid_ndevices++;
		mtx_lock(&bi->mtx);
		bi->state = BTHID_STATE_ATTACHING;
		bi->creating = false;
		mtx_unlock(&bi->mtx);
	}
	mtx_unlock(&bthid_global_mtx);
	if (error != 0)
		goto fail;

	taskqueue_enqueue(bi->tq, &bi->attach_task);
	return (0);

fail:
	/* The instance stays New, so the program may try again. */
	if (bi->tq != NULL) {
		taskqueue_free(bi->tq);
		bi->tq = NULL;
	}
	free(bi->rdesc, M_BTHID);
	bi->rdesc = NULL;
	bi->rdesc_len = 0;
	mtx_lock(&bi->mtx);
	bi->creating = false;
	mtx_unlock(&bi->mtx);
	return (error);
}

/*
 * BTHID_ANSWER (docs/bthid.md, 4).  The data is copied in before the
 * lock is taken.  Only the open question, once read, can be answered.
 */
static int
bthid_answer(struct bthid_instance *bi, const struct bthid_answer *ba)
{
	struct bthid_question *q;
	uint8_t *buf = NULL;
	int error;

	if (ba->reserved != 0 || ba->error > ELAST)
		return (EINVAL);
	if (ba->length > BTHID_MAX_REPORT)
		return (EMSGSIZE);
	if (ba->length > 0) {
		if (ba->error != 0)
			return (EINVAL);
		buf = malloc(ba->length, M_BTHID, M_WAITOK);
		error = copyin((const void *)(uintptr_t)ba->data, buf,
		    ba->length);
		if (error != 0)
			goto out;
	}

	mtx_lock(&bi->mtx);
	q = bi->q;
	if (bi->state == BTHID_STATE_NEW) {
		error = EINVAL;
	} else if (q == NULL || q->req.rec.sequence != ba->sequence ||
	    !q->read || q->answered) {
		/* Too late, not yet read, or never asked. */
		error = ESRCH;
	} else if (q->req.rec.operation == BTHID_OP_SET && ba->length != 0) {
		error = EINVAL;
	} else if (q->req.rec.operation == BTHID_OP_GET && ba->error == 0 &&
	    ba->length == 0) {
		error = EINVAL;
	} else if (q->req.rec.operation == BTHID_OP_GET &&
	    ba->length > q->maxlen) {
		error = EMSGSIZE;
	} else if (q->req.rec.operation == BTHID_OP_GET && ba->length > 0 &&
	    q->req.rec.report_id != 0 && buf[0] != q->req.rec.report_id) {
		error = EINVAL;
	} else {
		if (ba->length > 0) {
			memcpy(q->buf, buf, ba->length);
			q->actlen = ba->length;
		}
		q->error = ba->error;
		q->answered = true;
		wakeup(q);
		error = 0;
	}
	mtx_unlock(&bi->mtx);
out:
	free(buf, M_BTHID);
	return (error);
}

/*
 * BTHID_SET_LINK (docs/bthid.md, 4 and 6).  Repeating the current value
 * is not an error.  With the link down, the open question and those
 * waiting their turn end with ENOTCONN; input and OUTPUT go on.
 */
static int
bthid_set_link(struct bthid_instance *bi, uint32_t up)
{
	int error = 0;

	if (up > 1)
		return (EINVAL);
	mtx_lock(&bi->mtx);
	if (bi->state == BTHID_STATE_NEW) {
		error = EINVAL;
	} else {
		bi->link_up = up != 0;
		if (!bi->link_up)
			bthid_wake_questions(bi);
	}
	mtx_unlock(&bi->mtx);
	return (error);
}

static int
bthid_ioctl(struct cdev *dev __unused, u_long cmd, caddr_t data,
    int fflag __unused, struct thread *td __unused)
{
	struct bthid_instance *bi;
	struct bthid_info *info;
	int error;

	error = devfs_get_cdevpriv((void **)&bi);
	if (error != 0)
		return (error);

	switch (cmd) {
	case BTHID_GET_INFO:
		info = (struct bthid_info *)data;
		memset(info, 0, sizeof(*info));
		info->version = BTHID_VERSION;
		info->max_nvlist = BTHID_MAX_NVLIST;
		info->max_descriptor = BTHID_MAX_DESCRIPTOR;
		info->max_report = BTHID_MAX_REPORT;
		info->max_record = BTHID_MAX_RECORD;
		info->queue_length = BTHID_QUEUE_LENGTH;
		info->timeout_ms = atomic_load_int(&bthid_timeout_ms);
		return (0);

	case BTHID_CREATE:
		return (bthid_create(bi, (const struct bthid_create *)data));

	case BTHID_ANSWER:
		return (bthid_answer(bi, (const struct bthid_answer *)data));

	case BTHID_SET_LINK:
		return (bthid_set_link(bi, *(uint32_t *)data));

	case FIONBIO:
		/* The file's flag is kept above the driver; read(2) checks it. */
		return (0);

	case FIOASYNC:
		/* No SIGIO: programs wait with kqueue, poll or select. */
		return (*(int *)data != 0 ? EINVAL : 0);

	default:
		return (ENOTTY);
	}
}

static int
bthid_modevent(module_t mod __unused, int what, void *arg __unused)
{
	struct make_dev_args mda;
	int error;

	switch (what) {
	case MOD_LOAD:
		mtx_init(&bthid_global_mtx, "bthid", NULL, MTX_DEF);
		bthid_instances = 0;
		bthid_ndevices = 0;
		bthid_unloading = false;

		make_dev_args_init(&mda);
		mda.mda_flags = MAKEDEV_WAITOK | MAKEDEV_CHECKNAME;
		mda.mda_devsw = &bthid_cdevsw;
		mda.mda_uid = UID_ROOT;
		mda.mda_gid = GID_WHEEL;
		mda.mda_mode = 0600;
		error = make_dev_s(&mda, &bthid_cdev, "bthid");
		if (error != 0)
			mtx_destroy(&bthid_global_mtx);
		return (error);

	case MOD_QUIESCE:
		mtx_lock(&bthid_global_mtx);
		error = bthid_instances != 0 ? EBUSY : 0;
		mtx_unlock(&bthid_global_mtx);
		return (error);

	case MOD_UNLOAD:
		/* Checked again here: "kldunload -f" ignores MOD_QUIESCE. */
		mtx_lock(&bthid_global_mtx);
		if (bthid_instances != 0) {
			mtx_unlock(&bthid_global_mtx);
			return (EBUSY);
		}
		bthid_unloading = true;
		mtx_unlock(&bthid_global_mtx);

		/* Waits for any thread still inside the driver. */
		destroy_dev(bthid_cdev);
		mtx_destroy(&bthid_global_mtx);
		return (0);

	case MOD_SHUTDOWN:
		return (0);

	default:
		return (EOPNOTSUPP);
	}
}

/*
 * A file's modules are unloaded in the reverse order of loading
 * (module_register_init() in sys/kern/kern_module.c).  The character
 * device is loaded last, so that it is unloaded first and can refuse
 * while an instance is open, before the drivers are removed.
 */
extern driver_t hidbus_driver;

DRIVER_MODULE_ORDERED(bthid, root, bthid_driver, NULL, NULL,
    SI_ORDER_MIDDLE);
DRIVER_MODULE_ORDERED(hidbus, bthid, hidbus_driver, NULL, NULL,
    SI_ORDER_MIDDLE);
DEV_MODULE_ORDERED(bthid, bthid_modevent, NULL, SI_ORDER_ANY);
MODULE_VERSION(bthid, 1);
MODULE_DEPEND(bthid, hid, 1, 1, 1);
MODULE_DEPEND(bthid, hidbus, 1, 1, 1);
