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
 * A queue of fixed-size items, first in, first out, for items that may hold
 * keys (docs/engine.md, rule 6): every copy it leaves behind is wiped, when
 * an item is taken out, when the array grows and when the queue is
 * cleared or freed.
 *
 * It holds no state of its own.  Each caller keeps its queue in its own
 * structure and its own policy: its limit, which items may be dropped
 * once it is reached, what to do when memory runs out, and how to wake
 * its loop.  bluetoothd has one thread, so a queue is never used by two
 * calls at once.
 */

#ifndef _EVQ_H_
#define	_EVQ_H_

#include <stdbool.h>
#include <stddef.h>

struct evq {
	void		*v;		/* cap items of size bytes */
	size_t		 size;		/* one item's */
	size_t		 n, cap;
	size_t		 max;		/* 0: no limit */
};

/* An empty queue of items of size bytes; past max items, see evq_push(). */
void	evq_init(struct evq *q, size_t size, size_t max);

/*
 * Copies item in at the end.  0; ENOBUFS when the queue holds max items
 * or more and item may be dropped, which it then is; ENOMEM when there is
 * no memory for a larger array, the item not queued.
 */
int	evq_push(struct evq *q, const void *item, bool droppable);

/* Takes the first item out into item.  false when the queue is empty. */
bool	evq_pop(struct evq *q, void *item);

size_t	evq_len(const struct evq *q);

/* Drops every item. */
void	evq_clear(struct evq *q);

/* Drops every item and the array; the queue is empty, as from evq_init(). */
void	evq_free(struct evq *q);

#ifdef EVQ_TESTING
extern void	*(*evq_calloc)(size_t n, size_t size);
#endif

#endif /* !_EVQ_H_ */
