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
 * bluetoothd for the first working mouse: one adapter, its devices kept
 * in /var/db/bluetooth, its HID devices given to /dev/bthid.  It uses the
 * adapter graph that /etc/rc.d/bluetooth built (D79), runs as root with
 * its privileged part in the same process, and stays in the foreground;
 * daemon(8) may run it.  The client socket comes with task C7.
 *
 *	bluetoothd [-d] adapter
 */

#include <sys/types.h>
#include <sys/event.h>
#include <sys/stat.h>

#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>

#include "daemon.h"
#include "engine.h"
#include "priv.h"

#define	STORE_DIR	"/var/db/bluetooth"
#define	CONF_DEFAULT	"/etc/defaults/bluetooth.device.conf"
#define	CONF_DIR	"/etc/bluetooth"

static void
usage(void)
{
	fprintf(stderr, "usage: bluetoothd [-d] adapter\n");
	exit(1);
}

static void
priv_log(int prio, const char *msg)
{
	syslog(prio, "priv: %s", msg);
}

/* Until the client socket: events are only logged. */
static void
on_event(void *arg, const struct daemon_event *ev)
{
	(void)arg;
	if (ev->kind == DAEMON_DEVICE && ev->warning == DAEMON_W_KEY_REFUSED)
		syslog(LOG_WARNING, "a paired device refused its key");
}

/* local_name, as /etc/rc.d/bluetooth reads it: the adapter's file wins. */
static bool
conf_name(const char *adapter, char *name, size_t size)
{
	char path[64];
	const char *files[2];
	bool found;
	FILE *f;
	int i;

	(void)snprintf(path, sizeof(path), "%s/%s.conf", CONF_DIR, adapter);
	files[0] = CONF_DEFAULT;
	files[1] = path;
	found = false;
	for (i = 0; i < 2; i++) {
		if ((f = fopen(files[i], "r")) == NULL)
			continue;
		if (daemon_conf_name(f, name, size) == 1)
			found = true;
		fclose(f);
	}
	return (found);
}

int
main(int argc, char *argv[])
{
	char name[ENGINE_NAME_MAX + 1];
	struct daemon *d;
	struct kevent k[3];
	const char *adapter;
	int ch, kq, n, storefd, i, opts;
	bool done;

	opts = LOG_PID;
	while ((ch = getopt(argc, argv, "d")) != -1) {
		switch (ch) {
		case 'd':
			opts |= LOG_PERROR;
			break;
		default:
			usage();
		}
	}
	argc -= optind;
	argv += optind;
	if (argc != 1)
		usage();
	adapter = argv[0];
	if (strlen(adapter) >= PRIV_ADAPTER_NAME_SIZE)
		errx(1, "%s: not an adapter name", adapter);
	openlog("bluetoothd", opts, LOG_DAEMON);
	priv_set_log(priv_log);

	if (mkdir(STORE_DIR, 0700) != 0 && errno != EEXIST)
		err(1, "%s", STORE_DIR);
	if ((storefd = open(STORE_DIR, O_RDONLY | O_DIRECTORY |
	    O_CLOEXEC)) < 0)
		err(1, "%s", STORE_DIR);
	if ((d = daemon_new(adapter, storefd,
	    conf_name(adapter, name, sizeof(name)) ? name : NULL,
	    on_event, NULL)) == NULL)
		err(1, "%s", adapter);
	close(storefd);

	if ((kq = kqueue()) < 0)
		err(1, "kqueue");
	signal(SIGTERM, SIG_IGN);
	signal(SIGINT, SIG_IGN);
	EV_SET(&k[0], daemon_fd(d), EVFILT_READ, EV_ADD, 0, 0, NULL);
	EV_SET(&k[1], SIGTERM, EVFILT_SIGNAL, EV_ADD, 0, 0, NULL);
	EV_SET(&k[2], SIGINT, EVFILT_SIGNAL, EV_ADD, 0, 0, NULL);
	if (kevent(kq, k, 3, NULL, 0, NULL) != 0)
		err(1, "kevent");
	syslog(LOG_INFO, "started on %s", adapter);

	for (done = false; !done; ) {
		if ((n = kevent(kq, NULL, 0, k, 3, NULL)) < 0) {
			if (errno == EINTR)
				continue;
			syslog(LOG_ERR, "kevent: %m");
			break;
		}
		for (i = 0; i < n; i++)
			if (k[i].filter == EVFILT_SIGNAL)
				done = true;
		daemon_run(d);
	}
	/* Closing the input devices removes them (roadmap, 3.10). */
	daemon_free(d);
	syslog(LOG_INFO, "stopped");
	return (0);
}
