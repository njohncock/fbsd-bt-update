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

#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "match.h"

bool
match_is_id(const char *arg)
{
	size_t i;

	if (strlen(arg) != MATCH_ID_LEN)
		return (false);
	for (i = 0; i < MATCH_ID_LEN; i++)
		if (!isxdigit((unsigned char)arg[i]))
			return (false);
	return (true);
}

int
match_list_put(struct match_list *l, const char *id, const char *name,
    int signal)
{
	struct match_dev *d;
	char *nid, *nname;
	size_t i;
	int *s;

	for (i = 0; i < l->n; i++)
		if (strcmp(l->d[i].id, id) == 0)
			break;
	if (i == l->n) {
		if (l->n == l->cap) {
			if ((d = reallocarray(l->d, l->cap + 16,
			    sizeof(*d))) == NULL)
				return (-1);
			l->d = d;
			if ((s = reallocarray(l->signal, l->cap + 16,
			    sizeof(*s))) == NULL)
				return (-1);
			l->signal = s;
			l->cap += 16;
		}
		if ((nid = strdup(id)) == NULL)
			return (-1);
		if ((nname = strdup("")) == NULL) {
			free(nid);
			return (-1);
		}
		l->d[i].id = nid;
		l->d[i].name = nname;
		l->d[i].alias = NULL;
		l->signal[i] = 127;
		l->n++;
	}
	if (name != NULL && name[0] != '\0' &&
	    strcmp(l->d[i].name, name) != 0) {
		if ((nname = strdup(name)) == NULL)
			return (-1);
		free((char *)(uintptr_t)l->d[i].name);
		l->d[i].name = nname;
	}
	if (signal != 127)
		l->signal[i] = signal;
	return (0);
}

void
match_list_free(struct match_list *l)
{
	size_t i;

	for (i = 0; i < l->n; i++) {
		free((char *)(uintptr_t)l->d[i].id);
		free((char *)(uintptr_t)l->d[i].name);
	}
	free(l->d);
	free(l->signal);
	l->d = NULL;
	l->signal = NULL;
	l->n = l->cap = 0;
}

bool
match_shown(const char *want, bool pairing, const char *name)
{
	struct match_dev d;

	if (pairing)
		return (false);
	if (want == NULL)
		return (true);
	if (name == NULL)
		return (false);
	d.id = "";
	d.name = name;
	d.alias = NULL;
	return (match_device(want, &d, 1) == 0);
}

int
match_device(const char *arg, const struct match_dev *devs, size_t n)
{
	size_t i;
	int found;

	found = MATCH_NONE;
	for (i = 0; i < n; i++) {
		if (strcmp(devs[i].name, arg) != 0 &&
		    (devs[i].alias == NULL || strcmp(devs[i].alias, arg) != 0))
			continue;
		if (found != MATCH_NONE)
			return (MATCH_SEVERAL);
		found = (int)i;
	}
	return (found);
}

int
match_handle(const char *arg, unsigned *h, bool *octal)
{
	const char *p = arg;
	unsigned long v = 0;
	int base = 10, digits = 0;

	*octal = false;
	if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
		base = 16;
		p += 2;
	} else if (p[0] == '0' && p[1] != '\0') {
		*octal = true;
		return (-1);
	}
	for (; *p != '\0'; p++, digits++) {
		int d;

		if (*p >= '0' && *p <= '9')
			d = *p - '0';
		else if (base == 16 && *p >= 'a' && *p <= 'f')
			d = *p - 'a' + 10;
		else if (base == 16 && *p >= 'A' && *p <= 'F')
			d = *p - 'A' + 10;
		else
			return (-1);
		v = v * base + d;
		if (v > 0xffff)
			return (-1);
	}
	if (digits == 0 || v == 0)
		return (-1);
	*h = (unsigned)v;
	return (0);
}
