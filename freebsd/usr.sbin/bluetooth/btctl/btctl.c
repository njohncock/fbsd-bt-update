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
 * btctl: tells bluetoothd what to do, over its client socket
 * (docs/client.md).  For the first working mouse:
 *
 *	btctl devices
 *	btctl scan [seconds]
 *	btctl pair device [-y]
 *	btctl forget device
 *	btctl watch
 *
 * It is a client like any other, and may wait: one request at a time.
 */

#include <sys/types.h>
#include <sys/nv.h>
#include <sys/socket.h>
#include <sys/un.h>

#include <err.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define	PATH		"/var/run/bluetoothd.sock"	/* client.md, 2 */
#define	VERSION		0
#define	IN_MAX		32768

static int			 fd;
static uint64_t			 next_id = 1;
static volatile sig_atomic_t	 stop;

static void
usage(void)
{
	fprintf(stderr, "usage: btctl devices\n"
	    "       btctl scan [seconds]\n"
	    "       btctl pair device [-y]\n"
	    "       btctl forget device\n"
	    "       btctl watch\n");
	exit(2);
}

static void
on_signal(int sig)
{
	(void)sig;
	stop = 1;
}

/* One message: a packed nvlist, ended with MSG_EOR (section 2). */
static void
put(nvlist_t *nvl)
{
	size_t len, off;
	ssize_t n;
	void *buf;

	if ((buf = nvlist_pack(nvl, &len)) == NULL)
		err(1, "nvlist_pack");
	nvlist_destroy(nvl);
	for (off = 0; off < len; off += (size_t)n)
		if ((n = send(fd, (char *)buf + off, len - off, MSG_EOR)) < 0)
			err(1, "send");
	free(buf);
}

/* The next message; NULL after timeout_ms, or on a signal. */
static nvlist_t *
get(int timeout_ms)
{
	static uint8_t buf[IN_MAX];
	struct pollfd p;
	struct msghdr mh;
	struct iovec iov;
	nvlist_t *nvl;
	size_t len;
	ssize_t n;

	for (len = 0;;) {
		p.fd = fd;
		p.events = POLLIN;
		if (len == 0) {
			n = poll(&p, 1, timeout_ms);
			if (n < 0 && errno == EINTR)
				return (NULL);
			if (n < 0)
				err(1, "poll");
			if (n == 0)
				return (NULL);
		}
		if (len == sizeof(buf))
			errx(1, "a message from bluetoothd is too long");
		memset(&mh, 0, sizeof(mh));
		iov.iov_base = buf + len;
		iov.iov_len = sizeof(buf) - len;
		mh.msg_iov = &iov;
		mh.msg_iovlen = 1;
		if ((n = recvmsg(fd, &mh, 0)) < 0) {
			if (errno == EINTR && len == 0)
				return (NULL);
			if (errno == EINTR)
				continue;
			err(1, "recv");
		}
		if (n == 0)
			errx(1, "bluetoothd closed the connection");
		len += (size_t)n;
		if (mh.msg_flags & MSG_EOR)
			break;
	}
	if ((nvl = nvlist_unpack(buf, len, 0)) == NULL)
		errx(1, "a message from bluetoothd could not be read");
	return (nvl);
}

static nvlist_t *
request(const char *op)
{
	nvlist_t *nvl;

	nvl = nvlist_create(0);
	nvlist_add_number(nvl, "id", next_id++);
	nvlist_add_string(nvl, "op", op);
	return (nvl);
}

static const char *
str(const nvlist_t *nvl, const char *key)
{
	return (nvlist_exists_string(nvl, key) ?
	    nvlist_get_string(nvl, key) : "?");
}

static void
print_device(const nvlist_t *d)
{
	printf("%s  %s  %-8s %s%s  %s\n", str(d, "device"), str(d, "address"),
	    str(d, "kind"),
	    nvlist_exists_bool(d, "paired") && nvlist_get_bool(d, "paired") ?
	    "paired" : "-",
	    nvlist_exists_bool(d, "connected") &&
	    nvlist_get_bool(d, "connected") ? ", connected" : "",
	    str(d, "name"));
}

/* Events are shown as they come; the reply to id is returned. */
static nvlist_t *
wait_reply(uint64_t id, int timeout_ms)
{
	nvlist_t *m;

	for (;;) {
		if ((m = get(timeout_ms)) == NULL)
			return (NULL);
		if (nvlist_exists_number(m, "id") &&
		    nvlist_exists_string(m, "error") &&
		    nvlist_get_number(m, "id") == id)
			return (m);
		if (nvlist_exists_string(m, "event")) {
			const char *e = nvlist_get_string(m, "event");

			if (strcmp(e, "found") == 0)
				print_device(m);
			else if (strcmp(e, "question") == 0 &&
			    strcmp(str(m, "kind"), "show-code") == 0)
				printf("Type %s on the device, then Enter.\n",
				    str(m, "code"));
			else if (strcmp(e, "device") == 0) {
				if (nvlist_exists_bool(m, "removed"))
					printf("removed %s\n",
					    str(m, "device"));
				else
					print_device(m);
				if (nvlist_exists_string_array(m,
				    "warnings"))
					printf("  warning: %s\n",
					    nvlist_get_string_array(m,
					    "warnings", NULL)[0]);
			} else if (strcmp(e, "lost") == 0)
				printf("(some events were lost)\n");
			fflush(stdout);
		}
		nvlist_destroy(m);
	}
}

/* Sends a request and waits for its reply's error word. */
static char *
call(nvlist_t *req, nvlist_t **out)
{
	uint64_t id = nvlist_get_number(req, "id");
	nvlist_t *m;
	char *word;

	put(req);
	while ((m = wait_reply(id, -1)) == NULL)
		;
	word = strdup(nvlist_get_string(m, "error"));
	if (out != NULL)
		*out = m;
	else
		nvlist_destroy(m);
	return (word);
}

static void
check(char *word, const char *what)
{
	if (strcmp(word, "ok") != 0)
		errx(1, "%s: %s", what, word);
	free(word);
}

static void
cmd_devices(void)
{
	const nvlist_t * const *items;
	nvlist_t *req, *r;
	uint64_t from;
	size_t i, n;

	for (from = 0;;) {
		req = request("devices");
		nvlist_add_number(req, "from", from);
		check(call(req, &r), "devices");
		if (nvlist_exists_nvlist_array(r, "items")) {
			items = nvlist_get_nvlist_array(r, "items", &n);
			for (i = 0; i < n; i++)
				print_device(items[i]);
		}
		if (!nvlist_exists_number(r, "next")) {
			nvlist_destroy(r);
			break;
		}
		from = nvlist_get_number(r, "next");
		nvlist_destroy(r);
	}
}

static void
cmd_scan(int seconds)
{
	nvlist_t *req, *m;
	uint64_t id;
	time_t end;

	req = request("scan");
	id = nvlist_get_number(req, "id");
	put(req);
	end = time(NULL) + seconds;
	while (!stop && time(NULL) < end) {
		if ((m = wait_reply(id, 500)) != NULL)
			errx(1, "scan: %s", nvlist_get_string(m, "error"));
	}
	req = request("cancel");
	nvlist_add_number(req, "request", id);
	put(req);
	while ((m = wait_reply(id, -1)) == NULL)
		;
	nvlist_destroy(m);
}

static void
cmd_pair(const char *dev, bool yes)
{
	nvlist_t *req;
	char *word, line[16];

	req = request("pair");
	nvlist_add_string(req, "device", dev);
	nvlist_add_bool(req, "can-show", true);
	nvlist_add_bool(req, "can-enter", false);
	if (yes)
		nvlist_add_bool(req, "agreed", true);
	word = call(req, NULL);
	if (strcmp(word, "needs-confirmation") == 0) {
		free(word);
		printf("This device pairs without a code, so nothing proves "
		    "it is the one you mean.\nPair with %s? [y/N] ", dev);
		fflush(stdout);
		if (fgets(line, sizeof(line), stdin) == NULL ||
		    (line[0] != 'y' && line[0] != 'Y'))
			errx(1, "not paired");
		req = request("pair");
		nvlist_add_string(req, "device", dev);
		nvlist_add_bool(req, "can-show", true);
		nvlist_add_bool(req, "can-enter", false);
		nvlist_add_bool(req, "agreed", true);
		word = call(req, NULL);
	}
	check(word, "pair");
	printf("paired\n");
}

static void
cmd_forget(const char *dev)
{
	nvlist_t *req;

	req = request("forget");
	nvlist_add_string(req, "device", dev);
	check(call(req, NULL), "forget");
}

static void
cmd_watch(void)
{
	nvlist_t *req;

	req = request("watch");
	nvlist_add_bool(req, "on", true);
	check(call(req, NULL), "watch");
	while (!stop)
		(void)wait_reply(0, 500);	/* events only */
}

int
main(int argc, char *argv[])
{
	struct sockaddr_un sun;
	struct sigaction sa;
	nvlist_t *req, *r;
	char *word;

	if (argc < 2)
		usage();
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = on_signal;	/* no SA_RESTART: waits end */
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGTERM, &sa, NULL);

	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_UNIX;
	(void)strlcpy(sun.sun_path, PATH, sizeof(sun.sun_path));
	if ((fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0)) < 0)
		err(1, "socket");
	if (connect(fd, (struct sockaddr *)&sun, sizeof(sun)) != 0)
		err(1, "%s", PATH);
	req = request("hello");
	nvlist_add_number(req, "version", VERSION);
	word = call(req, &r);
	if (strcmp(word, "ok") != 0)
		errx(1, "hello: %s", word);
	free(word);
	nvlist_destroy(r);

	if (strcmp(argv[1], "devices") == 0 && argc == 2)
		cmd_devices();
	else if (strcmp(argv[1], "scan") == 0 && argc <= 3)
		cmd_scan(argc == 3 ? atoi(argv[2]) : 10);
	else if (strcmp(argv[1], "pair") == 0 && (argc == 3 || (argc == 4 &&
	    strcmp(argv[3], "-y") == 0)))
		cmd_pair(argv[2], argc == 4);
	else if (strcmp(argv[1], "forget") == 0 && argc == 3)
		cmd_forget(argv[2]);
	else if (strcmp(argv[1], "watch") == 0 && argc == 2)
		cmd_watch();
	else
		usage();
	close(fd);
	return (0);
}
