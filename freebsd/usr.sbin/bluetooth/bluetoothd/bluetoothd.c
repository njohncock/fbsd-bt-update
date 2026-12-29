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
 * bluetoothd: one adapter, LE and Classic, its devices kept in
 * /var/db/bluetooth, its HID devices given to /dev/bthid.  It uses the
 * adapter graph that /etc/rc.d/bluetooth built (D79), runs as _bluetooth
 * in capability mode with its privileged part in bluetoothd.casper, a
 * second process (priv.h, sandbox.h), and stays in the foreground;
 * daemon(8) may run it.  Clients talk to it over CLIENT_PATH, open to
 * every user: root and the bluetooth group may change things, others
 * only look (docs/client.md, sections 2 and 3).
 *
 *	bluetoothd [-d] adapter
 */

#include <sys/param.h>
#include <sys/event.h>
#include <sys/linker.h>
#include <sys/module.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>

#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <pwd.h>
#ifdef WITH_CASPER
#include <libcasper.h>
#endif
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>

#include "client.h"
#include "daemon.h"
#include "engine.h"
#include "log.h"
#include "priv.h"
#include "sandbox.h"
#include "stack.h"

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
	log_msg(prio, "priv: %s", msg);
}

/*
 * The client socket: a stale one is replaced.  Mode 0666: every request
 * is checked against the client's level (client.md, sections 2 and 3).
 */
static int
listen_socket(void)
{
	struct sockaddr_un sun;
	mode_t old;
	int fd;

	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_UNIX;
	(void)strlcpy(sun.sun_path, CLIENT_PATH, sizeof(sun.sun_path));
	if ((fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK |
	    SOCK_CLOEXEC, 0)) < 0)
		err(1, "socket");
	if (unlink(CLIENT_PATH) != 0 && errno != ENOENT)
		err(1, "%s", CLIENT_PATH);
	old = umask(0077);
	if (bind(fd, (struct sockaddr *)&sun, sizeof(sun)) != 0)
		err(1, "%s", CLIENT_PATH);
	umask(old);
	if (chmod(CLIENT_PATH, 0666) != 0 || listen(fd, 16) != 0)
		err(1, "%s", CLIENT_PATH);
	return (fd);
}

/*
 * The settings files /etc/rc.d/bluetooth reads, in its order: opened
 * before the sandbox, read only inside it (docs/casper.md, section 7).
 * A missing one is -1.
 */
static void
conf_open(const char *adapter, int fds[SANDBOX_CONF_MAX])
{
	char path[64];

	(void)snprintf(path, sizeof(path), "%s/%s.conf", CONF_DIR, adapter);
	fds[0] = open(CONF_DEFAULT, O_RDONLY | O_CLOEXEC);
	fds[1] = open(path, O_RDONLY | O_CLOEXEC);
}

/* local_name from them: the adapter's file, the last, wins. */
static bool
conf_name(int fds[SANDBOX_CONF_MAX], char *name, size_t size)
{
	bool found;
	FILE *f;
	int i;

	found = false;
	for (i = 0; i < SANDBOX_CONF_MAX; i++) {
		if (fds[i] < 0)
			continue;
		if ((f = fdopen(fds[i], "r")) == NULL) {
			close(fds[i]);
		} else {
			if (daemon_conf_name(f, name, size) == 1)
				found = true;
			fclose(f);
		}
		fds[i] = -1;
	}
	return (found);
}

/*
 * The store belongs to the daemon's user (docs/store.md, section 1).  A
 * new one is given to it here, as root; an old one that is not its own
 * is left alone, since its files would not be used either.
 */
static int
store_open(const struct passwd *pw)
{
	struct stat st;
	int fd;

	if (mkdir(STORE_DIR, 0700) == 0) {
		if (chown(STORE_DIR, pw->pw_uid, pw->pw_gid) != 0)
			err(1, "%s", STORE_DIR);
	} else if (errno != EEXIST)
		err(1, "%s", STORE_DIR);
	if ((fd = open(STORE_DIR, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) < 0)
		err(1, "%s", STORE_DIR);
	if (fstat(fd, &st) != 0)
		err(1, "%s", STORE_DIR);
	if (st.st_uid != pw->pw_uid)
		errx(1, "%s belongs to uid %u, not %s: chown -R %s:%s %s",
		    STORE_DIR, (unsigned)st.st_uid, SANDBOX_USER, SANDBOX_USER,
		    SANDBOX_USER, STORE_DIR);
	return (fd);
}

/*
 * Before anything is opened: every service is forked from the process
 * cap_init() leaves, as it is then (docs/casper.md, section 7).
 */
static void
start_casper(int opts)
{
#ifdef WITH_CASPER
	cap_channel_t *casper;

	if ((casper = cap_init()) == NULL)
		err(1, "cap_init");
	if ((errno = priv_init(casper)) != 0)
		err(1, "bluetoothd.casper");
	if ((errno = log_init(casper, "bluetoothd", opts, LOG_DAEMON)) != 0)
		err(1, "system.syslog");
	cap_close(casper);
#else
	(void)opts;
#endif
}

int
main(int argc, char *argv[])
{
	char name[ENGINE_NAME_MAX + 1], kpath[MAXPATHLEN];
	struct sandbox sb;
	struct passwd *pw;
	struct group *gr;
	gid_t control_gid;
	struct clients *cl;
	struct daemon *d;
	struct kevent k[4];
	const char *adapter, *who;
	int ch, kq, n, i, opts, status;
	bool done, named;

	/* Nothing from whoever started it goes into the sandbox. */
	closefrom(STDERR_FILENO + 1);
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
	/* Only one stack runs (docs/casper.md, section 7, step 1; D105). */
	if ((errno = stack_other(&who)) == EEXIST)
		errx(1, "%s is running: the base Bluetooth stack is in use; "
		    "stop it first (service hcsecd stop, service bthidd stop)",
		    who);
	else if (errno != 0)
		err(1, "reading the process list");
	/*
	 * This project's Netgraph modules, not the base system's (task F10).
	 * ng_hci is loaded from the kernel's own folder first, as
	 * rc.d/bluetooth would load it when the adapter appears.
	 */
	if (modfind("ng_hci") == -1 && kldload("ng_hci") == -1 &&
	    errno != EEXIST)
		err(1, "loading ng_hci");
	if ((errno = stack_ours(kpath, sizeof(kpath))) == ENOENT)
		errx(1, "%s is the base system's ng_hci, not this project's: "
		    "start the kernel that has this project's modules "
		    "(docs/settings.md, Starting at boot)",
		    kpath[0] != '\0' ? kpath : "the loaded module");
	else if (errno != 0)
		err(1, "reading %s", STACK_MARKER);
	/*
	 * openlog() opens nothing without LOG_NDELAY; called first, the
	 * services inherit the name and LOG_PID, which bluetoothd.casper
	 * uses when it logs itself.
	 */
	(void)log_init(NULL, "bluetoothd", opts, LOG_DAEMON);	/* openlog() */
	priv_set_log(priv_log);
	start_casper(opts);
	if (!priv_separate())
		log_msg(LOG_WARNING, "built without Casper: the privileged part "
		    "runs in this process");

	/* What needs a path or root, before the sandbox (section 7). */
	if ((pw = getpwnam(SANDBOX_USER)) == NULL)
		errx(1, "no user %s: pw useradd %s (docs/casper.md, 7)",
		    SANDBOX_USER, SANDBOX_USER);
	/* The group database cannot be read in the sandbox (section 3). */
	if ((gr = getgrnam(CLIENT_GROUP)) != NULL)
		control_gid = gr->gr_gid;
	else {
		control_gid = CLIENT_NO_GROUP;
		log_msg(LOG_NOTICE, "no group %s: only root has Control "
		    "(pw groupadd %s; docs/casper.md, 7)", CLIENT_GROUP,
		    CLIENT_GROUP);
	}
	endgrent();
	sb.store = store_open(pw);
	sb.listen = listen_socket();
	conf_open(adapter, sb.conf);
	if ((errno = sandbox_prepare()) != 0)
		err(1, "preparing the sandbox");
	if ((errno = sandbox_drop(pw->pw_uid, pw->pw_gid)) != 0)
		err(1, "becoming %s", SANDBOX_USER);
	if ((errno = sandbox_limit(&sb)) != 0)
		err(1, "limiting descriptors");
	if ((errno = sandbox_enter()) != 0)
		err(1, "capability mode");

	/* Only now what comes from outside: settings, store, adapter. */
	named = conf_name(sb.conf, name, sizeof(name));
	if ((cl = clients_new(sb.listen, control_gid)) == NULL)
		err(1, "clients");
	if ((d = daemon_new(adapter, sb.store, named ? name : NULL,
	    clients_event, cl)) == NULL)
		err(1, "%s", adapter);
	clients_attach(cl, d);
	close(sb.store);

	if ((kq = kqueue()) < 0)
		err(1, "kqueue");
	signal(SIGTERM, SIG_IGN);
	signal(SIGINT, SIG_IGN);
	EV_SET(&k[0], daemon_fd(d), EVFILT_READ, EV_ADD, 0, 0, NULL);
	EV_SET(&k[1], SIGTERM, EVFILT_SIGNAL, EV_ADD, 0, 0, NULL);
	EV_SET(&k[2], SIGINT, EVFILT_SIGNAL, EV_ADD, 0, 0, NULL);
	EV_SET(&k[3], clients_fd(cl), EVFILT_READ, EV_ADD, 0, 0, NULL);
	if (kevent(kq, k, 4, NULL, 0, NULL) != 0)
		err(1, "kevent");
	log_msg(LOG_INFO, "started on %s", adapter);

	status = 0;
	for (done = false; !done; ) {
		if ((n = kevent(kq, NULL, 0, k, 4, NULL)) < 0) {
			if (errno == EINTR)
				continue;
			log_msg(LOG_ERR, "kevent: %m");
			break;
		}
		for (i = 0; i < n; i++)
			if (k[i].filter == EVFILT_SIGNAL)
				done = true;
		clients_run(cl);
		daemon_run(d);
		/* Both are restarted together (docs/casper.md, section 7). */
		if (!priv_alive()) {
			log_msg(LOG_ERR, "bluetoothd.casper has gone; exiting");
			status = 1;
			break;
		}
	}
	/* Closing the input devices removes them (roadmap, 3.10). */
	clients_free(cl);
	daemon_free(d);
	close(sb.listen);
	/*
	 * The socket's name cannot be removed in capability mode; the next
	 * start replaces it (listen_socket()).
	 */
	log_msg(LOG_INFO, "stopped");
	return (status);
}
