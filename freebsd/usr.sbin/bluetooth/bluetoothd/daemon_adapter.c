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
 * The daemon's adapter settings: its name, power and Secure Simple
 * Pairing, and the name in the configuration file (daemon.h).
 */

#include <sys/types.h>
#include <sys/event.h>
#include <sys/stat.h>

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>

#include "daemon.h"
#include "hid.h"
#include "hid_abilities.h"
#include "classic.h"
#include "le.h"
#include "log.h"
#include "daemon_impl.h"

/* --- Adapter settings --- */

/*
 * Off (D123): what waits ends, the list is emptied, and every link is
 * ended once the empty list is set, as disconnect does.  The adapter
 * keeps its power: HCI has no command to take it away.
 */
static void
turn_off(struct daemon *d)
{
	int i;

	d->on = false;
	if (d->p.active)
		(void)le_cancel(d->le, d->p.ereq);
	for (i = 0; i < EREQS_MAX; i++)
		if (d->ereqs[i].used && d->ereqs[i].kind == E_CONNECT)
			(void)le_cancel(d->le, d->ereqs[i].num);
	for (i = 0; i < DEVS_MAX; i++)
		if (d->devs[i].used && d->devs[i].connected)
			d->devs[i].drop = true;
	reconnect(d);
}

bool
daemon_adapter(const struct daemon *d, struct daemon_adapter *out)
{
	if (d->le == NULL)
		return (false);
	adapter_info(d, out);
	return (true);
}

void
daemon_addr(const struct daemon *d, uint8_t addr[ENGINE_ADDR_SIZE])
{
	/* The last adapter's while there is none; zero before the first. */
	memcpy(addr, d->addr, ENGINE_ADDR_SIZE);
}

int
daemon_adapter_set(struct daemon *d, uint32_t req, const uint8_t *name,
    size_t name_len, int on)
{
	struct device_store_adapter a;
	bool changed = false;
	int error;

	if (name_len > DEVICE_STORE_NAME_MAX ||
	    (name != NULL && memchr(name, '\0', name_len) != NULL) ||
	    on < -1 || on > 1)
		return (EINVAL);
	if (d->le == NULL) {
		daemon_reply(d, req, ENXIO);
		return (0);
	}
	if (name != NULL) {
		char now[ENGINE_NAME_MAX + 1];

		if (d->saved_newer) {
			log_msg(LOG_WARNING, "name not saved: the adapter "
			    "file is a newer version's");
			daemon_reply(d, req, EEXIST);
			return (0);
		}
		a = d->saved;			/* keeps ssp_off */
		memset(a.name, 0, sizeof(a.name));
		memcpy(a.name, name, name_len);
		a.name_len = name_len;
		if (device_store_adapter_save(d->dirfd, &a) != 0) {
			error = errno;
			log_msg(LOG_ERR, "name not saved: %s",
			    strerror(error));
			daemon_reply(d, req, error);
			return (0);
		}
		d->saved = a;
		name_now(d, now);
		if ((error = le_set_name(d->le, now)) != 0)
			log_msg(LOG_WARNING, "name \"%s\" not used: %s",
			    now, strerror(error));
		changed = true;
	}
	if (on != -1 && (on == 1) != d->on) {
		if (on == 1) {
			d->on = true;
			reconnect(d);
		} else
			turn_off(d);
		log_msg(LOG_INFO, "%s turned %s", d->adapter,
		    on ? "on" : "off");
		changed = true;
	}
	if (changed)
		tell_adapter(d, false);
	daemon_reply(d, req, 0);
	return (0);
}

int
daemon_adapter_ssp(struct daemon *d, uint32_t req, bool on)
{
	struct device_store_adapter a;

	if (d->le == NULL) {
		daemon_reply(d, req, ENXIO);
		return (0);
	}
	if ((d->saved.ssp_off == 0) == on) {
		daemon_reply(d, req, 0);
		return (0);
	}
	if (d->saved_newer) {
		log_msg(LOG_WARNING, "setting not saved: the adapter file is "
		    "a newer version's");
		daemon_reply(d, req, EEXIST);
		return (0);
	}
	a = d->saved;
	a.ssp_off = on ? 0 : 1;
	if (device_store_adapter_save(d->dirfd, &a) != 0) {
		int error = errno;

		log_msg(LOG_ERR, "setting not saved: %s", strerror(error));
		daemon_reply(d, req, error);
		return (0);
	}
	d->saved = a;
	log_msg(LOG_INFO, "%s: Secure Simple Pairing set %s, from the next "
	    "start of the Classic engine%s", d->adapter, on ? "on" : "off",
	    on ? "" : "; if on now, until the adapter is reset");
	tell_adapter(d, false);
	daemon_reply(d, req, 0);
	return (0);
}

/* --- The name in the configuration file --- */

/*
 * One value as sh(1) would read it without expanding anything: a word,
 * or text in single or double quotes, then nothing but a comment.
 * Anything that would need a shell is refused.
 */
static int
conf_value(const char *s, char *out, size_t size)
{
	const char *end;
	size_t n;

	if (*s == '"' || *s == '\'') {
		if ((end = strchr(s + 1, *s)) == NULL)
			return (-1);
		n = (size_t)(end - s - 1);
		if (*s == '"' && strcspn(s + 1, "$`\\") < n)
			return (-1);
		s++;
		end++;
	} else {
		n = strcspn(s, " \t#");
		if (strcspn(s, "$`\\\"';&|<>(){}*?[]~") < n)
			return (-1);
		end = s + n;
	}
	while (*end == ' ' || *end == '\t')
		end++;
	if (*end != '\0' && *end != '#')
		return (-1);
	if (n == 0 || n >= size || memchr(s, '\0', n) != NULL)
		return (-1);
	memcpy(out, s, n);
	out[n] = '\0';
	return (1);
}

int
daemon_conf_name(FILE *f, char *name, size_t size)
{
	char line[512], value[ENGINE_NAME_MAX + 1], last[ENGINE_NAME_MAX + 1];
	const char *s;
	size_t n;
	int result;

	result = 0;
	while (fgets(line, sizeof(line), f) != NULL) {
		n = strlen(line);
		while (n > 0 && isspace((unsigned char)line[n - 1]))
			line[--n] = '\0';
		for (s = line; *s == ' ' || *s == '\t'; s++)
			;
		if (strncmp(s, "local_name=", 11) != 0)
			continue;
		if (conf_value(s + 11, value, sizeof(value)) != 1 ||
		    strlen(value) >= size) {
			log_msg(LOG_WARNING, "local_name not understood: %s",
			    s);
			result = -1;	/* the last line is the one used */
			continue;
		}
		(void)strlcpy(last, value, sizeof(last));
		result = 1;
	}
	if (result == 1)
		(void)strlcpy(name, last, size);
	return (result);
}
