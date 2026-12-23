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
 * So far only the empty frame: /dev/bthid, one instance per open, and
 * BTHID_GET_INFO.  No device is created yet, so every instance stays
 * in the state "New".
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/conf.h>
#include <sys/filio.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/mutex.h>

#include <dev/hid/bthid.h>

static MALLOC_DEFINE(M_BTHID, "bthid", "Bluetooth HID instances");

/* One per open of /dev/bthid. */
struct bthid_instance {
	int	state;
#define	BTHID_STATE_NEW	0
};

static d_open_t		bthid_open;
static d_read_t		bthid_read;
static d_write_t	bthid_write;
static d_ioctl_t	bthid_ioctl;

static struct cdevsw bthid_cdevsw = {
	.d_version =	D_VERSION,
	.d_open =	bthid_open,
	.d_read =	bthid_read,
	.d_write =	bthid_write,
	.d_ioctl =	bthid_ioctl,
	.d_name =	"bthid",
};

static struct cdev *bthid_cdev;

/*
 * The number of open instances, and whether the module is going away.
 * Unloading is refused while an instance is open (docs/bthid.md,
 * section 8); once it has begun, a new open fails.
 */
static struct mtx bthid_global_mtx;
static u_int bthid_instances;
static bool bthid_unloading;

static void
bthid_dtor(void *data)
{
	struct bthid_instance *bi = data;

	free(bi, M_BTHID);

	mtx_lock(&bthid_global_mtx);
	KASSERT(bthid_instances > 0, ("bthid: instance count underflow"));
	bthid_instances--;
	mtx_unlock(&bthid_global_mtx);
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
	bi->state = BTHID_STATE_NEW;

	error = devfs_set_cdevpriv(bi, bthid_dtor);
	if (error != 0) {
		/* The destructor was not set, so undo its work here. */
		free(bi, M_BTHID);
		mtx_lock(&bthid_global_mtx);
		bthid_instances--;
		mtx_unlock(&bthid_global_mtx);
	}
	return (error);
}

static int
bthid_read(struct cdev *dev __unused, struct uio *uio __unused,
    int ioflag __unused)
{
	struct bthid_instance *bi;
	int error;

	error = devfs_get_cdevpriv((void **)&bi);
	if (error != 0)
		return (error);

	/* Nothing can be read before BTHID_CREATE. */
	return (EINVAL);
}

static int
bthid_write(struct cdev *dev __unused, struct uio *uio __unused,
    int ioflag __unused)
{
	struct bthid_instance *bi;
	int error;

	error = devfs_get_cdevpriv((void **)&bi);
	if (error != 0)
		return (error);

	/* Nothing can be written before BTHID_CREATE. */
	return (EINVAL);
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
		info->timeout_ms = BTHID_TIMEOUT_MS;
		return (0);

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

DEV_MODULE(bthid, bthid_modevent, NULL);
MODULE_VERSION(bthid, 1);
