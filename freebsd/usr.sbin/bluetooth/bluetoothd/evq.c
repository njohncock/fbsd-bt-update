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

/* A queue of fixed-size items that wipes what it leaves behind (evq.h). */

#include <sys/types.h>

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "evq.h"

#define	FIRST_CAP	16		/* the first array's, then doubled */

#ifdef EVQ_TESTING
void	*(*evq_calloc)(size_t, size_t) = calloc;
#define	CALLOC	evq_calloc
#else
#define	CALLOC	calloc
#endif

void
evq_init(struct evq *q, size_t size, size_t max)
{
	memset(q, 0, sizeof(*q));
	q->size = size;
	q->max = max;
}

int
evq_push(struct evq *q, const void *item, bool droppable)
{
	uint8_t *n;
	size_t cap;

	if (q->n == q->cap) {
		if (droppable && q->max != 0 && q->cap >= q->max)
			return (ENOBUFS);
		cap = q->cap == 0 ? FIRST_CAP : q->cap * 2;
		/* Not realloc(): the old copy may hold keys. */
		if ((n = CALLOC(cap, q->size)) == NULL)
			return (ENOMEM);
		if (q->v != NULL) {
			memcpy(n, q->v, q->n * q->size);
			explicit_bzero(q->v, q->cap * q->size);
			free(q->v);
		}
		q->v = n;
		q->cap = cap;
	}
	memcpy((uint8_t *)q->v + q->n * q->size, item, q->size);
	q->n++;
	return (0);
}

bool
evq_pop(struct evq *q, void *item)
{
	uint8_t *v = q->v;

	if (q->n == 0)
		return (false);
	memcpy(item, v, q->size);
	q->n--;
	memmove(v, v + q->size, q->n * q->size);
	explicit_bzero(v + q->n * q->size, q->size);
	return (true);
}

size_t
evq_len(const struct evq *q)
{
	return (q->n);
}

void
evq_clear(struct evq *q)
{
	if (q->v != NULL)
		explicit_bzero(q->v, q->n * q->size);
	q->n = 0;
}

void
evq_free(struct evq *q)
{
	if (q->v != NULL) {
		explicit_bzero(q->v, q->cap * q->size);
		free(q->v);
	}
	q->v = NULL;
	q->n = q->cap = 0;
}
