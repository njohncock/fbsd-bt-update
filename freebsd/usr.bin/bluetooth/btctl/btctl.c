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
 * (docs/client.md), as btctl(1) and docs/settings.md describe:
 *
 *	btctl devices
 *	btctl scan [seconds] [--classic | --le]
 *	btctl pair device [-y] [-t seconds] [--pin pin] [--classic | --le]
 *	btctl forget device
 *	btctl watch
 *	btctl connect device
 *	btctl disconnect device
 *	btctl set device reconnect on|off
 *	btctl set device alias text
 *	btctl adapters
 *	btctl adapter on|off
 *	btctl adapter name text
 *	btctl adapter ssp on|off
 *	btctl refresh [resume]
 *	btctl gatt list device
 *	btctl gatt read device handle
 *	btctl gatt write device handle hex [--no-response]
 *	btctl gatt watch device handle [-t seconds]
 *
 * A known device is named by its ID, or by its name or alias if no other
 * known device has it (docs/settings.md); pair also takes the ID that
 * scan shows, or a name it scans for.  It is a client like any other, and
 * may wait: one request at a time.
 */

#include <sys/param.h>
#include <sys/nv.h>
#include <sys/socket.h>
#include <sys/un.h>

#include <ctype.h>
#include <err.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "client_proto.h"
#include "match.h"


static int			 fd;
static uint64_t			 next_id = 1;
static volatile sig_atomic_t	 stop;
static bool			 accepting;	/* btctl accept (G14) */
static bool			 gatt_ended;	/* gatt watch: the link went,
						   or the layout changed */
static struct match_list	*found_into;	/* pair by name (D129) */
static const char		*found_only;	/* pair by name: shown (K367) */
static bool			 found_quiet;	/* pairing: none shown */
static const char		*pin_given;	/* pair --pin (G2b2b) */
static const char		*transport_given; /* --classic, --le (K540) */

/* --classic or --le: true if arg is one, remembered (only one of them). */
static bool
transport_arg(const char *arg)
{
	const char *t;

	if (strcmp(arg, "--classic") == 0)
		t = CLIENT_TRANSPORT_CLASSIC;
	else if (strcmp(arg, "--le") == 0)
		t = CLIENT_TRANSPORT_LE;
	else
		return (false);
	if (transport_given != NULL && strcmp(transport_given, t) != 0)
		errx(2, "--classic and --le: one or the other");
	transport_given = t;
	return (true);
}

static void
add_transport(nvlist_t *req)
{

	if (transport_given != NULL)
		nvlist_add_string(req, "transport", transport_given);
}

static void
usage(void)
{
	fprintf(stderr, "usage: btctl devices\n"
	    "       btctl scan [seconds] [--classic | --le]\n"
	    "       btctl pair device [-y] [-t seconds] [--pin pin] "
	    "[--classic | --le]\n"
	    "       btctl accept [-t seconds]\n"
	    "       btctl forget device\n"
	    "       btctl watch\n"
	    "       btctl connect device\n"
	    "       btctl disconnect device\n"
	    "       btctl set device reconnect on|off\n"
	    "       btctl set device alias text\n"
	    "       btctl adapters\n"
	    "       btctl adapter on|off\n"
	    "       btctl adapter name text\n"
	    "       btctl adapter ssp on|off\n"
	    "       btctl refresh [resume]\n"
	    "       btctl gatt list device\n"
	    "       btctl gatt read device handle\n"
	    "       btctl gatt write device handle hex [--no-response]\n"
	    "       btctl gatt watch device handle [-t seconds]\n");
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
	static uint8_t buf[CLIENT_OUT_MAX];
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

/*
 * A device event's warning in words (client.md, section 6); a word this
 * btctl does not know is shown as it came.
 */
static void
print_warning(const nvlist_t *m)
{
	const char *w, *name;

	w = nvlist_get_string_array(m, "warnings", NULL)[0];
	name = nvlist_exists_string(m, "alias") ?
	    nvlist_get_string(m, "alias") : str(m, "name");
	if (strcmp(w, "key-refused") == 0)
		printf("  warning: %s no longer accepts its saved key.\n"
		    "  It may have been reset or paired elsewhere, or "
		    "something may be imitating it.\n"
		    "  It is not reconnected. To pair it again, forget it "
		    "and pair it:\n"
		    "    btctl forget %s\n", name, str(m, "device"));
	else if (strcmp(w, "abilities-changed") == 0)
		printf("  warning: %s now declares abilities it did not "
		    "declare before.\n", name);
	else
		printf("  warning: %s\n", w);
}

static void
print_device(const nvlist_t *d)
{
	printf("%s  %s  %-8s %s%s  %s", str(d, "device"), str(d, "address"),
	    str(d, "kind"),
	    nvlist_exists_bool(d, "paired") && nvlist_get_bool(d, "paired") ?
	    "paired" : "-",
	    nvlist_exists_bool(d, "connected") &&
	    nvlist_get_bool(d, "connected") ? ", connected" : "",
	    str(d, "name"));
	if (nvlist_exists_string(d, "alias"))
		printf("  (alias \"%s\")", nvlist_get_string(d, "alias"));
	if (nvlist_exists_string(d, "transport") &&
	    strcmp(nvlist_get_string(d, "transport"),
	    CLIENT_TRANSPORT_CLASSIC) == 0)
		printf("  (classic)");
	if (nvlist_exists_bool(d, "reconnect") &&
	    !nvlist_get_bool(d, "reconnect"))
		printf("  (reconnect off)");
	if (nvlist_exists_bool(d, "key-refused") &&
	    nvlist_get_bool(d, "key-refused"))
		printf("  (key refused)");
	if (nvlist_exists_string_array(d, "abilities")) {
		const char * const *a;
		size_t i, n;

		a = nvlist_get_string_array(d, "abilities", &n);
		printf("  [");
		for (i = 0; i < n; i++)
			printf("%s%s", i == 0 ? "" : ",", a[i]);
		printf("]");
	}
	if (nvlist_exists_number(d, "battery") &&
	    nvlist_get_number(d, "battery") <= 100)
		printf("  battery %u%%",
		    (unsigned)nvlist_get_number(d, "battery"));
	printf("\n");
}

static void
print_adapter(const nvlist_t *a)
{
	printf("%s  %s  %s  %s%s\n", str(a, "address"), str(a, "unit"),
	    nvlist_exists_bool(a, "on") && !nvlist_get_bool(a, "on") ?
	    "off" : "on",
	    str(a, "name"),
	    nvlist_exists_bool(a, "ssp") && !nvlist_get_bool(a, "ssp") ?
	    "  (Secure Simple Pairing off)" : "");
}

/*
 * An enter-pin question (G2b2b): --pin's PIN, or one typed; an empty
 * line refuses.  The reply to the answer is not waited for.
 */
static void
answer_pin(const nvlist_t *q)
{
	nvlist_t *req;
	char line[64];
	size_t n;

	req = request(CLIENT_OP_ANSWER);
	nvlist_add_number(req, "request", nvlist_get_number(q, "id"));
	if (pin_given != NULL)
		nvlist_add_string(req, "code", pin_given);
	else {
		printf("The device asks for a PIN (often 0000); type it and "
		    "press Enter,\nor press Enter alone to refuse: ");
		fflush(stdout);
		if (fgets(line, sizeof(line), stdin) == NULL)
			line[0] = '\0';
		n = strcspn(line, "\r\n");
		line[n] = '\0';
		if (n == 0)
			nvlist_add_bool(req, "accept", false);
		else if (n > 16) {
			printf("A PIN has at most 16 characters; refused.\n");
			nvlist_add_bool(req, "accept", false);
		} else
			nvlist_add_string(req, "code", line);
		explicit_bzero(line, sizeof(line));
	}
	put(req);
}

/*
 * A compare question (G2b2c): whether the device shows the same number.
 * Only "y" or "yes" is a yes; -y does not answer it.  The reply to the
 * answer is not waited for.
 */
static void
answer_compare(const nvlist_t *q)
{
	nvlist_t *req;
	char line[16];
	size_t n;

	if (accepting)		/* G14: who asks, before the number */
		printf("%s (%s) asks to pair.\n", str(q, "name"),
		    str(q, "address"));
	printf("Does the device show %s? Type y if it does, n if not: ",
	    str(q, "code"));
	fflush(stdout);
	if (fgets(line, sizeof(line), stdin) == NULL)
		line[0] = '\0';
	n = strcspn(line, "\r\n");
	line[n] = '\0';
	req = request(CLIENT_OP_ANSWER);
	nvlist_add_number(req, "request", nvlist_get_number(q, "id"));
	nvlist_add_bool(req, "accept", strcmp(line, "y") == 0 ||
	    strcmp(line, "yes") == 0);
	put(req);
}

/*
 * An incoming question (G14): a device that started pairing without a
 * code.  Only "y" or "yes" lets it in.  The reply is not waited for.
 */
static void
answer_incoming(const nvlist_t *q)
{
	nvlist_t *req;
	char line[16];
	size_t n;

	printf("%s (%s) asks to pair without a code, so nothing proves it "
	    "is the device you mean.\nLet it pair? Type y if so, n if not: ",
	    str(q, "name"), str(q, "address"));
	fflush(stdout);
	if (fgets(line, sizeof(line), stdin) == NULL)
		line[0] = '\0';
	n = strcspn(line, "\r\n");
	line[n] = '\0';
	req = request(CLIENT_OP_ANSWER);
	nvlist_add_number(req, "request", nvlist_get_number(q, "id"));
	nvlist_add_bool(req, "accept", strcmp(line, "y") == 0 ||
	    strcmp(line, "yes") == 0);
	put(req);
}

/* Events are shown as they come; the reply to id is returned. */
/*
 * A value, as hex octets, and as text too if every octet is printable;
 * "(empty)" for none.  No key: an empty value.
 */
static void
print_value(const nvlist_t *m)
{
	const uint8_t *v;
	size_t i, n = 0;
	bool text;

	v = nvlist_exists_binary(m, "value") ?
	    nvlist_get_binary(m, "value", &n) : NULL;
	text = n > 0;
	for (i = 0; i < n; i++) {
		printf("%s%02x", i == 0 ? "" : " ", v[i]);
		if (v[i] < 0x20 || v[i] > 0x7e)
			text = false;
	}
	if (text)
		printf("  \"%.*s\"", (int)n, (const char *)v);
	printf("%s\n", n == 0 ? "(empty)" : "");
}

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

			if (strcmp(e, CLIENT_EV_FOUND) == 0) {
				if (match_shown(found_only, found_quiet,
				    nvlist_exists_string(m, "name") ?
				    nvlist_get_string(m, "name") : NULL))
					print_device(m);
				if (found_into != NULL &&
				    nvlist_exists_string(m, "device") &&
				    match_list_put(found_into,
				    nvlist_get_string(m, "device"),
				    nvlist_exists_string(m, "name") ?
				    nvlist_get_string(m, "name") : NULL,
				    nvlist_exists_number(m, "signal") ?
				    (int)(int64_t)nvlist_get_number(m,
				    "signal") : 127) != 0)
					err(1, "match_list_put");
			}
			else if (strcmp(e, CLIENT_EV_QUESTION) == 0 &&
			    strcmp(str(m, "kind"), CLIENT_Q_SHOW_CODE) == 0)
				printf("Type %s on the device, then Enter.\n",
				    str(m, "code"));
			else if (strcmp(e, CLIENT_EV_QUESTION) == 0 &&
			    strcmp(str(m, "kind"), CLIENT_Q_ENTER_PIN) == 0 &&
			    nvlist_exists_number(m, "id"))
				answer_pin(m);
			else if (strcmp(e, CLIENT_EV_QUESTION) == 0 &&
			    strcmp(str(m, "kind"), CLIENT_Q_COMPARE) == 0 &&
			    nvlist_exists_number(m, "id"))
				answer_compare(m);
			else if (strcmp(e, CLIENT_EV_QUESTION) == 0 &&
			    strcmp(str(m, "kind"), CLIENT_Q_INCOMING) == 0 &&
			    nvlist_exists_number(m, "id"))
				answer_incoming(m);
			else if (strcmp(e, CLIENT_EV_DEVICE) == 0) {
				if (nvlist_exists_bool(m, "removed"))
					printf("removed %s\n",
					    str(m, "device"));
				else
					print_device(m);
				if (nvlist_exists_string_array(m,
				    "warnings"))
					print_warning(m);
			} else if (strcmp(e, CLIENT_EV_ADAPTER) == 0) {
				if (nvlist_exists_bool(m, "removed"))
					printf("adapter %s removed\n",
					    str(m, "address"));
				else {
					printf("adapter ");
					print_adapter(m);
				}
			} else if (strcmp(e, CLIENT_EV_LOST) == 0)
				printf("(some events were lost)\n");
			else if (strcmp(e, CLIENT_EV_VALUE) == 0 &&
			    nvlist_exists_number(m, "handle")) {
				printf("0x%04jx: ", (uintmax_t)
				    nvlist_get_number(m, "handle"));
				print_value(m);
			} else if (strcmp(e, CLIENT_EV_GATT_ENDED) == 0) {
				printf("the link to %s ended\n",
				    str(m, "device"));
				gatt_ended = true;
			} else if (strcmp(e, CLIENT_EV_GATT_CHANGED) == 0) {
				printf("the services of %s changed: list them "
				    "again with gatt list\n", str(m, "device"));
				gatt_ended = true;
			}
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
	if (strcmp(word, CLIENT_W_OK) != 0)
		errx(1, "%s: %s", what, word);
	free(word);
}

/*
 * Every known device, in parts (client.md, section 4); fn is called for
 * each.
 */
static void
each_device(void (*fn)(const nvlist_t *, void *), void *arg)
{
	const nvlist_t * const *items;
	nvlist_t *req, *r;
	uint64_t from;
	size_t i, n;

	for (from = 0;;) {
		req = request(CLIENT_OP_DEVICES);
		nvlist_add_number(req, "from", from);
		check(call(req, &r), "devices");
		if (nvlist_exists_nvlist_array(r, "items")) {
			items = nvlist_get_nvlist_array(r, "items", &n);
			for (i = 0; i < n; i++)
				fn(items[i], arg);
		}
		if (!nvlist_exists_number(r, "next")) {
			nvlist_destroy(r);
			break;
		}
		from = nvlist_get_number(r, "next");
		nvlist_destroy(r);
	}
}

struct known {
	struct match_dev	*d;
	size_t			 n, cap;
};

static char *
dup_or_null(const nvlist_t *d, const char *key)
{
	char *s;

	if (!nvlist_exists_string(d, key))
		return (NULL);
	if ((s = strdup(nvlist_get_string(d, key))) == NULL)
		err(1, "strdup");
	return (s);
}

static void
add_known(const nvlist_t *d, void *arg)
{
	struct known *k = arg;
	struct match_dev *m;
	char *name;

	if (k->n == k->cap) {
		k->cap = k->cap == 0 ? 16 : 2 * k->cap;
		if ((m = reallocarray(k->d, k->cap, sizeof(*m))) == NULL)
			err(1, "reallocarray");
		k->d = m;
	}
	m = &k->d[k->n++];
	m->id = dup_or_null(d, "device");
	m->alias = dup_or_null(d, "alias");
	if ((name = dup_or_null(d, "name")) == NULL &&
	    (name = strdup("")) == NULL)
		err(1, "strdup");
	m->name = name;
	if (m->id == NULL)
		errx(1, "a device without an ID");
}

/*
 * The ID of the device that arg names, into id: arg itself if it is an
 * ID, otherwise the one known device with that name or alias.
 */
static void
resolve(const char *arg, char id[MATCH_ID_LEN + 1])
{
	struct known k;
	size_t i;
	int found;

	if (match_is_id(arg)) {
		for (i = 0; i < MATCH_ID_LEN; i++)
			id[i] = (char)tolower((unsigned char)arg[i]);
		id[MATCH_ID_LEN] = '\0';
		return;
	}
	memset(&k, 0, sizeof(k));
	each_device(add_known, &k);
	found = match_device(arg, k.d, k.n);
	if (found == MATCH_SEVERAL) {
		fprintf(stderr, "btctl: more than one device is called "
		    "\"%s\"; give one of their IDs:\n", arg);
		for (i = 0; i < k.n; i++)
			if (match_device(arg, &k.d[i], 1) == 0)
				fprintf(stderr, "  %s  %s\n", k.d[i].id,
				    k.d[i].name);
		exit(1);
	}
	if (found == MATCH_NONE)
		errx(1, "no known device is called \"%s\"", arg);
	(void)strlcpy(id, k.d[found].id, MATCH_ID_LEN + 1);
	for (i = 0; i < k.n; i++) {
		free((char *)(uintptr_t)k.d[i].id);
		free((char *)(uintptr_t)k.d[i].name);
		free((char *)(uintptr_t)k.d[i].alias);
	}
	free(k.d);
}

static void
print_one(const nvlist_t *d, void *arg)
{
	(void)arg;
	print_device(d);
}

static void
cmd_devices(void)
{
	each_device(print_one, NULL);
}

static void
cmd_scan(int seconds)
{
	nvlist_t *req, *m;
	uint64_t id;
	time_t end;

	req = request(CLIENT_OP_SCAN);
	add_transport(req);
	id = nvlist_get_number(req, "id");
	put(req);
	end = time(NULL) + seconds;
	while (!stop && time(NULL) < end) {
		if ((m = wait_reply(id, 500)) != NULL)
			errx(1, "scan: %s", nvlist_get_string(m, "error"));
	}
	req = request(CLIENT_OP_CANCEL);
	nvlist_add_number(req, "request", id);
	put(req);
	while ((m = wait_reply(id, -1)) == NULL)
		;
	nvlist_destroy(m);
}

/* Milliseconds on a clock that only goes forward. */
static int64_t
now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ((int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

/* A pair reply's warning, if it has one (client.md, section 6). */
static void
pair_warning(nvlist_t *r)
{
	if (nvlist_exists_string_array(r, "warnings") &&
	    strcmp(nvlist_get_string_array(r, "warnings", NULL)[0],
	    "keyboard-without-code") == 0)
		fprintf(stderr, "warning: it advertises itself as a keyboard "
		    "but did not use a code\n");
	nvlist_destroy(r);
}

/* Pairs the device with ID dev: the reply's error word. */
static char *
pair_id(const char *dev, bool yes)
{
	nvlist_t *req, *r;
	char *word, line[16];

	req = request(CLIENT_OP_PAIR);
	nvlist_add_string(req, "device", dev);
	nvlist_add_bool(req, "can-show", true);
	nvlist_add_bool(req, "can-enter", true);
	add_transport(req);
	if (yes)
		nvlist_add_bool(req, "agreed", true);
	word = call(req, &r);
	pair_warning(r);
	if (strcmp(word, CLIENT_W_NEEDS_CONFIRMATION) == 0) {
		free(word);
		printf("This device pairs without a code, so nothing proves "
		    "it is the one you mean.\nPair with %s? [y/N] ", dev);
		fflush(stdout);
		if (fgets(line, sizeof(line), stdin) == NULL ||
		    (line[0] != 'y' && line[0] != 'Y'))
			errx(1, "not paired");
		req = request(CLIENT_OP_PAIR);
		nvlist_add_string(req, "device", dev);
		nvlist_add_bool(req, "can-show", true);
		nvlist_add_bool(req, "can-enter", true);
		nvlist_add_bool(req, "agreed", true);
		add_transport(req);
		word = call(req, &r);
		pair_warning(r);
	}
	return (word);
}

/*
 * Scans up to seconds for a device called name, waits PAIR_SETTLE_MS
 * after the first to catch a second, and pairs the one there is while
 * the scan runs (D129).
 */
#define	PAIR_SETTLE_MS	2000

static void
pair_by_scan(const char *name, bool yes, int seconds)
{
	struct match_list l;
	nvlist_t *req, *m;
	uint64_t id;
	int64_t end;
	size_t i;
	char *word;
	int found;

	memset(&l, 0, sizeof(l));
	found_into = &l;
	found_only = name;
	printf("Scanning up to %d seconds for \"%s\"...\n", seconds, name);
	req = request(CLIENT_OP_SCAN);
	add_transport(req);
	id = nvlist_get_number(req, "id");
	put(req);
	end = now_ms() + (int64_t)seconds * 1000;
	found = MATCH_NONE;
	while (!stop && now_ms() < end) {
		if ((m = wait_reply(id, 250)) != NULL)
			errx(1, "scan: %s", nvlist_get_string(m, "error"));
		if (found == MATCH_NONE &&
		    (found = match_device(name, l.d, l.n)) != MATCH_NONE &&
		    end > now_ms() + PAIR_SETTLE_MS)
			end = now_ms() + PAIR_SETTLE_MS;
	}
	found_into = NULL;
	found = match_device(name, l.d, l.n);
	word = NULL;
	/* The question stays the last line: the scan goes on unshown. */
	found_quiet = true;
	if (found >= 0 && !stop)
		word = pair_id(l.d[found].id, yes);
	req = request(CLIENT_OP_CANCEL);
	nvlist_add_number(req, "request", id);
	put(req);
	while ((m = wait_reply(id, -1)) == NULL)
		;
	nvlist_destroy(m);
	found_only = NULL;
	found_quiet = false;
	if (stop)
		errx(1, "stopped");
	if (found == MATCH_SEVERAL) {
		fprintf(stderr, "btctl: more than one device is called "
		    "\"%s\"; give one of their IDs:\n", name);
		for (i = 0; i < l.n; i++)
			if (match_device(name, &l.d[i], 1) == 0)
				fprintf(stderr, "  %s  %s\n", l.d[i].id,
				    l.d[i].name);
		exit(1);
	}
	if (found == MATCH_NONE)
		errx(1, "no device called \"%s\" was found in %d seconds; "
		    "is it in pairing mode?", name, seconds);
	match_list_free(&l);
	check(word, "pair");
	printf("paired\n");
}

/*
 * pair takes an ID, the name or alias of a known device (to pair it
 * again), or the name of a device to scan for (D129).
 */
static void
cmd_pair(const char *dev, bool yes, int seconds)
{
	struct known k;
	size_t i;
	char *word;
	int found;

	if (!match_is_id(dev)) {
		memset(&k, 0, sizeof(k));
		each_device(add_known, &k);
		found = match_device(dev, k.d, k.n);
		for (i = 0; i < k.n; i++) {
			free((char *)(uintptr_t)k.d[i].id);
			free((char *)(uintptr_t)k.d[i].name);
			free((char *)(uintptr_t)k.d[i].alias);
		}
		free(k.d);
		if (found == MATCH_NONE) {
			pair_by_scan(dev, yes, seconds);
			return;
		}
	}
	{
		char id[MATCH_ID_LEN + 1];

		resolve(dev, id);
		word = pair_id(id, yes);
	}
	if (strcmp(word, CLIENT_W_WRONG_TRANSPORT) == 0)
		errx(1, "pair: wrong-transport: the device was not found or "
		    "saved as %s;\nscan with btctl scan --%s, or pair without "
		    "--%s", strcmp(transport_given, CLIENT_TRANSPORT_LE) == 0 ?
		    "LE" : "Classic", transport_given, transport_given);
	if (strcmp(word, CLIENT_W_NO_DEVICE) == 0)
		errx(1, "pair: no-device: a scan's devices are kept a minute "
		    "after it ends;\nscan again, or pair by name: btctl pair "
		    "\"name\"");
	check(word, "pair");
	printf("paired\n");
}

static void
cmd_forget(const char *dev)
{
	char id[MATCH_ID_LEN + 1];
	nvlist_t *req;

	resolve(dev, id);
	req = request(CLIENT_OP_FORGET);
	nvlist_add_string(req, "device", id);
	check(call(req, NULL), "forget");
}

/*
 * connect waits for the link, up to the kernel's connect timeout; ^C
 * ends btctl, and with it the request (client.md, section 5).
 */
static void
cmd_connect(const char *dev)
{
	char id[MATCH_ID_LEN + 1];
	nvlist_t *req, *m;
	uint64_t n;

	resolve(dev, id);
	req = request(CLIENT_OP_CONNECT);
	nvlist_add_string(req, "device", id);
	n = nvlist_get_number(req, "id");
	put(req);
	while ((m = wait_reply(n, 500)) == NULL)
		if (stop)
			errx(1, "connect: interrupted");
	check(strdup(nvlist_get_string(m, "error")), "connect");
	nvlist_destroy(m);
	printf("connected\n");
}

/* --- GATT (client.md, section 4; task F6b1, D169) --- */

/* Names from Assigned Numbers (S6), 3.4, 3.7 and 3.8. */
static const struct {
	uint16_t	 uuid;
	const char	*name;
} uuid_names[] = {
	{ 0x1800, "GAP" },
	{ 0x1801, "GATT" },
	{ 0x180a, "Device Information" },
	{ 0x180d, "Heart Rate" },
	{ 0x180f, "Battery" },
	{ 0x1812, "Human Interface Device" },
	{ 0x2901, "Characteristic User Description" },
	{ 0x2902, "Client Characteristic Configuration" },
	{ 0x2904, "Characteristic Presentation Format" },
	{ 0x2908, "Report Reference" },
	{ 0x2a00, "Device Name" },
	{ 0x2a01, "Appearance" },
	{ 0x2a05, "Service Changed" },
	{ 0x2a19, "Battery Level" },
	{ 0x2a24, "Model Number String" },
	{ 0x2a25, "Serial Number String" },
	{ 0x2a26, "Firmware Revision String" },
	{ 0x2a27, "Hardware Revision String" },
	{ 0x2a28, "Software Revision String" },
	{ 0x2a29, "Manufacturer Name String" },
	{ 0x2a37, "Heart Rate Measurement" },
	{ 0x2a50, "PnP ID" },
};

static const char *
uuid_name(const char *uuid)
{
	unsigned long v;
	char *end;
	size_t i;

	if (strlen(uuid) != 4)
		return (NULL);
	v = strtoul(uuid, &end, 16);
	if (*end != '\0')
		return (NULL);
	for (i = 0; i < nitems(uuid_names); i++)
		if (uuid_names[i].uuid == v)
			return (uuid_names[i].name);
	return (NULL);
}

/* Core Vol 3 Part G, 3.3.1.1 */
static void
print_props(uint64_t p)
{
	static const struct {
		unsigned	 bit;
		const char	*word;
	} props[] = { { 0x01, "broadcast" }, { 0x02, "read" },
	    { 0x04, "write-without-response" }, { 0x08, "write" },
	    { 0x10, "notify" }, { 0x20, "indicate" }, { 0x80, "extended" } };
	size_t i;

	for (i = 0; i < nitems(props); i++)
		if (p & props[i].bit)
			printf(" %s", props[i].word);
	if (p & 0x40)
		printf(" 0x40");
}

/* The layout, every page of it, each attribute given to fn. */
static uint64_t
each_attr(const char *id, void (*fn)(const nvlist_t *, void *), void *arg)
{
	const nvlist_t * const *items;
	nvlist_t *req, *r;
	uint64_t from, gen = 0;
	size_t i, n;

	for (from = 0;;) {
		req = request(CLIENT_OP_GATT_LIST);
		nvlist_add_string(req, "device", id);
		nvlist_add_number(req, "from", from);
		check(call(req, &r), "gatt list");
		if (from > 0 && nvlist_get_number(r, "generation") != gen)
			errx(1, "gatt list: the layout changed; try again");
		gen = nvlist_get_number(r, "generation");
		if (nvlist_exists_nvlist_array(r, "items") && fn != NULL) {
			items = nvlist_get_nvlist_array(r, "items", &n);
			for (i = 0; i < n; i++)
				fn(items[i], arg);
		}
		if (!nvlist_exists_number(r, "next")) {
			nvlist_destroy(r);
			return (gen);
		}
		from = nvlist_get_number(r, "next");
		nvlist_destroy(r);
	}
}

static void
print_attr(const nvlist_t *a, void *arg)
{
	const char *type = nvlist_get_string(a, "type");
	const char *uuid = nvlist_get_string(a, "uuid");
	const char *name = uuid_name(uuid);

	(void)arg;
	printf("%s0x%04jx  %-14s  %s", strcmp(type, CLIENT_GATT_SERVICE) == 0 ? "" :
	    "  ", (uintmax_t)nvlist_get_number(a, "handle"), type, uuid);
	if (name != NULL)
		printf(" (%s)", name);
	if (nvlist_exists_number(a, "properties"))
		print_props(nvlist_get_number(a, "properties"));
	if (nvlist_exists_bool(a, "closed"))
		printf("  [closed]");
	printf("\n");
}

static void
cmd_gatt_list(const char *dev)
{
	char id[MATCH_ID_LEN + 1];

	resolve(dev, id);
	(void)each_attr(id, print_attr, NULL);
}

/* A handle from the command line, or exits (match_handle()) */
static unsigned
parse_handle(const char *arg)
{
	unsigned h;
	bool octal;

	if (match_handle(arg, &h, &octal) != 0) {
		if (octal)
			errx(1, "%s: a leading 0 is ambiguous: write 0x%s for "
			    "hex, or leave out the leading 0s", arg, arg);
		errx(1, "%s: not a handle (1 to 0xffff, decimal or 0x hex)",
		    arg);
	}
	return (h);
}

static void
cmd_gatt_read(const char *dev, const char *handle)
{
	char id[MATCH_ID_LEN + 1], *word;
	nvlist_t *req, *r;
	unsigned long h;
	uint64_t gen;

	h = parse_handle(handle);
	resolve(dev, id);
	gen = each_attr(id, NULL, NULL);
	req = request(CLIENT_OP_GATT_READ);
	nvlist_add_string(req, "device", id);
	nvlist_add_number(req, "generation", gen);
	nvlist_add_number(req, "handle", h);
	word = call(req, &r);
	if (strcmp(word, CLIENT_W_DEVICE_ERROR) == 0 ||
	    strcmp(word, CLIENT_W_NEEDS_PAIRING) == 0)
		errx(1, "gatt read: %s (ATT error 0x%02jx)", word,
		    (uintmax_t)nvlist_get_number(r, "code"));
	check(word, "gatt read");
	print_value(r);
	nvlist_destroy(r);
}

/*
 * Prints each value of handle as it comes, until seconds have gone (0:
 * no end), ^C, or the link ends (task F6b2b, D201).  The watch is turned
 * off at the end; it ends with the link, or with btctl, anyway.
 */
static void
cmd_gatt_watch(const char *dev, const char *handle, int seconds)
{
	char id[MATCH_ID_LEN + 1], *word;
	nvlist_t *req, *r;
	unsigned long h;
	uint64_t gen;
	time_t until;

	h = parse_handle(handle);
	resolve(dev, id);
	gen = each_attr(id, NULL, NULL);
	req = request(CLIENT_OP_GATT_WATCH);
	nvlist_add_string(req, "device", id);
	nvlist_add_number(req, "generation", gen);
	nvlist_add_number(req, "handle", h);
	nvlist_add_bool(req, "on", true);
	word = call(req, &r);
	if (strcmp(word, CLIENT_W_DEVICE_ERROR) == 0 ||
	    strcmp(word, CLIENT_W_NEEDS_PAIRING) == 0)
		errx(1, "gatt watch: %s (ATT error 0x%02jx)", word,
		    (uintmax_t)nvlist_get_number(r, "code"));
	check(word, "gatt watch");
	nvlist_destroy(r);
	printf("watching\n");
	fflush(stdout);
	until = seconds > 0 ? time(NULL) + seconds : 0;
	while (!stop && !gatt_ended && (until == 0 || time(NULL) < until))
		(void)wait_reply(0, 500);	/* events only */
	if (gatt_ended)
		exit(1);
	req = request(CLIENT_OP_GATT_WATCH);
	nvlist_add_string(req, "device", id);
	nvlist_add_number(req, "generation", gen);
	nvlist_add_number(req, "handle", h);
	nvlist_add_bool(req, "on", false);
	free(call(req, NULL));
}

/*
 * A value given as hex digits, two for each octet, such as 0a1b; empty
 * for none.  At most 512 octets (K48).
 */
static void
cmd_gatt_write(const char *dev, const char *handle, const char *hex,
    bool response)
{
	char id[MATCH_ID_LEN + 1], *word;
	uint8_t v[512];
	nvlist_t *req, *r;
	unsigned long h;
	uint64_t gen;
	size_t i, n;

	h = parse_handle(handle);
	n = strlen(hex);
	if (n % 2 != 0 || n / 2 > sizeof(v) ||
	    strspn(hex, "0123456789abcdefABCDEF") != n)
		errx(1, "%s: not a value (hex digits, two for each octet, "
		    "at most %zu octets)", hex, sizeof(v));
	for (i = 0; i < n / 2; i++)
		v[i] = (uint8_t)((digittoint(hex[2 * i]) << 4) |
		    digittoint(hex[2 * i + 1]));
	resolve(dev, id);
	gen = each_attr(id, NULL, NULL);
	req = request(CLIENT_OP_GATT_WRITE);
	nvlist_add_string(req, "device", id);
	nvlist_add_number(req, "generation", gen);
	nvlist_add_number(req, "handle", h);
	if (n > 0)		/* no key: an empty value */
		nvlist_add_binary(req, "value", v, n / 2);
	nvlist_add_bool(req, "response", response);
	word = call(req, &r);
	if (strcmp(word, CLIENT_W_DEVICE_ERROR) == 0 ||
	    strcmp(word, CLIENT_W_NEEDS_PAIRING) == 0)
		errx(1, "gatt write: %s (ATT error 0x%02jx)", word,
		    (uintmax_t)nvlist_get_number(r, "code"));
	check(word, "gatt write");
	nvlist_destroy(r);
}

static void
cmd_disconnect(const char *dev)
{
	char id[MATCH_ID_LEN + 1];
	nvlist_t *req;

	resolve(dev, id);
	req = request(CLIENT_OP_DISCONNECT);
	nvlist_add_string(req, "device", id);
	check(call(req, NULL), "disconnect");
	printf("disconnected; it stays away until \"btctl connect\" or "
	    "until bluetoothd restarts\n");
}

static void
cmd_set(const char *dev, const char *what, const char *value)
{
	char id[MATCH_ID_LEN + 1];
	nvlist_t *req;

	if (strcmp(what, "reconnect") == 0 && strcmp(value, "on") != 0 &&
	    strcmp(value, "off") != 0)
		usage();
	else if (strcmp(what, "reconnect") != 0 && strcmp(what, "alias") != 0)
		usage();
	resolve(dev, id);
	req = request(CLIENT_OP_DEVICE_SET);
	nvlist_add_string(req, "device", id);
	if (strcmp(what, "reconnect") == 0)
		nvlist_add_bool(req, "reconnect", strcmp(value, "on") == 0);
	else
		nvlist_add_string(req, "alias", value);
	check(call(req, NULL), "set");
}

static void
cmd_adapters(void)
{
	const nvlist_t * const *items;
	nvlist_t *m;
	size_t i, n;

	check(call(request(CLIENT_OP_ADAPTERS), &m), "adapters");
	if (!nvlist_exists_nvlist_array(m, "items"))
		printf("no adapter\n");
	else {
		items = nvlist_get_nvlist_array(m, "items", &n);
		for (i = 0; i < n; i++)
			print_adapter(items[i]);
	}
	nvlist_destroy(m);
}

/*
 * Off lasts until bluetoothd restarts (D123).  It is not a power state:
 * the adapter keeps its power and is left unused.
 */
static void
cmd_adapter_on(bool on)
{
	nvlist_t *req;

	req = request(CLIENT_OP_ADAPTER_SET);
	nvlist_add_bool(req, "on", on);
	check(call(req, NULL), "adapter");
	if (!on)
		printf("Bluetooth is off: no device is connected, so Bluetooth "
		    "keyboards and mice\nstop working until \"btctl adapter "
		    "on\" or until bluetoothd restarts.\nTo keep Bluetooth "
		    "off, disable it in rc.conf.\n");
}

static void
cmd_adapter_name(const char *name)
{
	nvlist_t *req;

	req = request(CLIENT_OP_ADAPTER_SET);
	nvlist_add_string(req, "name", name);
	check(call(req, NULL), "adapter");
}

/*
 * Saved; used from the next start of the Classic engine (G2b2b, D165).
 * Off: devices pair with a PIN.
 */
static void
cmd_adapter_ssp(bool on)
{
	nvlist_t *req;

	req = request(CLIENT_OP_ADAPTER_SET);
	nvlist_add_bool(req, "ssp", on);
	check(call(req, NULL), "adapter");
	printf("Secure Simple Pairing set %s. It takes effect when the "
	    "adapter is reset\n(service bluetooth restart ubt0) or "
	    "bluetoothd restarts;\n", on ? "on" : "off");
	printf("the adapter %s.\n", on ? "turns it on then, if it allows" :
	    "keeps it on until it is reset");
}

static void
cmd_refresh(const char *reason)
{
	nvlist_t *req;

	req = request(CLIENT_OP_REFRESH);
	nvlist_add_string(req, "reason", reason);
	check(call(req, NULL), "refresh");
}

static void
cmd_watch(void)
{
	nvlist_t *req;

	req = request(CLIENT_OP_WATCH);
	nvlist_add_bool(req, "on", true);
	check(call(req, NULL), "watch");
	while (!stop)
		(void)wait_reply(0, 500);	/* events only */
}

/*
 * pair device [-y] [-t seconds] [--pin pin]: the scan lasts 30 seconds
 * by default.
 */
static void
pair_args(int argc, char *argv[])
{
	const char *errstr;
	bool yes = false;
	int i, seconds = 30;

	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-y") == 0)
			yes = true;
		else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc) {
			seconds = (int)strtonum(argv[++i], 1, 600, &errstr);
			if (errstr != NULL)
				errx(2, "-t %s: %s (1 to 600 seconds)",
				    argv[i], errstr);
		} else if (transport_arg(argv[i]))
			;
		else if (strcmp(argv[i], "--pin") == 0 && i + 1 < argc) {
			pin_given = argv[++i];
			if (strlen(pin_given) < 1 || strlen(pin_given) > 16)
				errx(2, "--pin: 1 to 16 characters");
		} else
			usage();
	}
	cmd_pair(argv[0], yes, seconds);
}

/*
 * accept [-t seconds] (G14, D625): for 60 seconds by default, 31 to 60,
 * one unknown Classic device may start pairing from its own side, the
 * laptop discoverable meanwhile.  Ctrl-C ends it.
 */
static void
cmd_accept(int seconds)
{
	nvlist_t *req, *m;
	uint64_t id;
	char *word;

	req = request(CLIENT_OP_PAIR_INCOMING);
	nvlist_add_number(req, "seconds", (uint64_t)seconds);
	nvlist_add_bool(req, "can-show", true);
	nvlist_add_bool(req, "can-enter", false);
	id = nvlist_get_number(req, "id");
	put(req);
	accepting = true;
	printf("For %d seconds this computer can be found, and one device "
	    "may pair with it\nfrom its own Bluetooth settings. Ctrl-C "
	    "stops.\n", seconds);
	while ((m = wait_reply(id, 250)) == NULL && !stop)
		;
	if (m == NULL) {
		req = request(CLIENT_OP_CANCEL);
		nvlist_add_number(req, "request", id);
		put(req);
		while ((m = wait_reply(id, -1)) == NULL)
			;
	}
	word = strdup(nvlist_get_string(m, "error"));
	nvlist_destroy(m);
	if (stop && strcmp(word, CLIENT_W_OK) != 0)
		errx(1, "stopped");
	if (strcmp(word, "timed-out") == 0)
		errx(1, "no device paired in %d seconds", seconds);
	check(word, "accept");
	printf("paired\n");
}

static void
accept_args(int argc, char *argv[])
{
	const char *errstr;
	int seconds = 60;

	if (argc == 2 && strcmp(argv[0], "-t") == 0) {
		seconds = (int)strtonum(argv[1], 31, 60, &errstr);
		if (errstr != NULL)
			errx(2, "-t %s: %s (31 to 60 seconds)", argv[1],
			    errstr);
	} else if (argc != 0)
		usage();
	cmd_accept(seconds);
}

/* scan [seconds] [--classic | --le], in either order: 10 seconds. */
static void
scan_args(int argc, char *argv[])
{
	const char *errstr;
	int i, seconds = 10;
	bool given = false;

	for (i = 0; i < argc; i++) {
		if (transport_arg(argv[i]))
			continue;
		if (given)
			usage();
		seconds = (int)strtonum(argv[i], 1, 3600, &errstr);
		if (errstr != NULL)
			errx(2, "scan %s: %s (1 to 3600 seconds)", argv[i],
			    errstr);
		given = true;
	}
	cmd_scan(seconds);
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
	(void)strlcpy(sun.sun_path, CLIENT_PATH, sizeof(sun.sun_path));
	if ((fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0)) < 0)
		err(1, "socket");
	if (connect(fd, (struct sockaddr *)&sun, sizeof(sun)) != 0)
		err(1, "%s", CLIENT_PATH);
	req = request(CLIENT_OP_HELLO);
	nvlist_add_number(req, "version", CLIENT_VERSION);
	word = call(req, &r);
	if (strcmp(word, CLIENT_W_OK) != 0)
		errx(1, "hello: %s", word);
	free(word);
	nvlist_destroy(r);

	if (strcmp(argv[1], "devices") == 0 && argc == 2)
		cmd_devices();
	else if (strcmp(argv[1], "scan") == 0 && argc <= 4)
		scan_args(argc - 2, argv + 2);
	else if (strcmp(argv[1], "pair") == 0 && argc >= 3)
		pair_args(argc - 2, argv + 2);
	else if (strcmp(argv[1], "accept") == 0)
		accept_args(argc - 2, argv + 2);
	else if (strcmp(argv[1], "forget") == 0 && argc == 3)
		cmd_forget(argv[2]);
	else if (strcmp(argv[1], "watch") == 0 && argc == 2)
		cmd_watch();
	else if (strcmp(argv[1], "connect") == 0 && argc == 3)
		cmd_connect(argv[2]);
	else if (strcmp(argv[1], "disconnect") == 0 && argc == 3)
		cmd_disconnect(argv[2]);
	else if (strcmp(argv[1], "set") == 0 && argc == 5)
		cmd_set(argv[2], argv[3], argv[4]);
	else if (strcmp(argv[1], "adapters") == 0 && argc == 2)
		cmd_adapters();
	else if (strcmp(argv[1], "adapter") == 0 && argc == 3 &&
	    (strcmp(argv[2], "on") == 0 || strcmp(argv[2], "off") == 0))
		cmd_adapter_on(strcmp(argv[2], "on") == 0);
	else if (strcmp(argv[1], "adapter") == 0 && argc == 4 &&
	    strcmp(argv[2], "name") == 0)
		cmd_adapter_name(argv[3]);
	else if (strcmp(argv[1], "adapter") == 0 && argc == 4 &&
	    strcmp(argv[2], "ssp") == 0 && (strcmp(argv[3], "on") == 0 ||
	    strcmp(argv[3], "off") == 0))
		cmd_adapter_ssp(strcmp(argv[3], "on") == 0);
	else if (strcmp(argv[1], "gatt") == 0 && argc == 4 &&
	    strcmp(argv[2], "list") == 0)
		cmd_gatt_list(argv[3]);
	else if (strcmp(argv[1], "gatt") == 0 && argc == 5 &&
	    strcmp(argv[2], "read") == 0)
		cmd_gatt_read(argv[3], argv[4]);
	else if (strcmp(argv[1], "gatt") == 0 && (argc == 6 || (argc == 7 &&
	    strcmp(argv[6], "--no-response") == 0)) &&
	    strcmp(argv[2], "write") == 0)
		cmd_gatt_write(argv[3], argv[4], argv[5], argc == 6);
	else if (strcmp(argv[1], "gatt") == 0 && (argc == 5 || (argc == 7 &&
	    strcmp(argv[5], "-t") == 0)) && strcmp(argv[2], "watch") == 0) {
		const char *errstr = NULL;
		int seconds = 0;

		if (argc == 7) {
			seconds = (int)strtonum(argv[6], 1, 86400, &errstr);
			if (errstr != NULL)
				errx(2, "-t %s: %s (1 to 86400 seconds)",
				    argv[6], errstr);
		}
		cmd_gatt_watch(argv[3], argv[4], seconds);
	} else if (strcmp(argv[1], "refresh") == 0 && (argc == 2 ||
	    (argc == 3 && strcmp(argv[2], "resume") == 0)))
		cmd_refresh(argc == 3 ? "resume" : "adapters");
	else
		usage();
	close(fd);
	return (0);
}
