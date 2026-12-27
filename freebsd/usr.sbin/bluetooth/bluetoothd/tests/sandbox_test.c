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
 * Tests of sandbox.c (task E2b): each descriptor gets exactly the rights
 * listed for it; inside capability mode, as an ordinary user, everything
 * bluetoothd does with them still works (the store, a client, the
 * settings files, pairing's cryptography) and anything else is refused;
 * dropping to another user, as root only.  The sandboxed part runs in a
 * child, since ATF writes its result to a file at the end.
 */

#include <sys/types.h>
#include <sys/capsicum.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/ucred.h>
#include <sys/un.h>
#include <sys/wait.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

#include "device_store.h"
#include "le_crypto.h"
#include "sandbox.h"

#define	CONF_TEXT	"local_name=\"test\"\n"

/* A store directory, a listening client socket and one settings file. */
static void
make_sandbox(struct sandbox *sb)
{
	struct sockaddr_un sun;
	int fd;

	ATF_REQUIRE(mkdir("store", 0700) == 0);
	sb->store = open("store", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	ATF_REQUIRE(sb->store >= 0);

	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_UNIX;
	strlcpy(sun.sun_path, "c.sock", sizeof(sun.sun_path));
	sb->listen = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
	ATF_REQUIRE(sb->listen >= 0);
	ATF_REQUIRE(bind(sb->listen, (struct sockaddr *)&sun,
	    sizeof(sun)) == 0);
	ATF_REQUIRE(listen(sb->listen, 4) == 0);

	fd = open("conf", O_WRONLY | O_CREAT | O_TRUNC, 0600);
	ATF_REQUIRE(fd >= 0);
	ATF_REQUIRE(write(fd, CONF_TEXT, strlen(CONF_TEXT)) ==
	    (ssize_t)strlen(CONF_TEXT));
	close(fd);
	sb->conf[0] = open("conf", O_RDONLY | O_CLOEXEC);
	ATF_REQUIRE(sb->conf[0] >= 0);
	sb->conf[1] = -1;
}

static void
check_rights(int fd, const cap_rights_t *want, const char *what)
{
	cap_rights_t got;

	ATF_REQUIRE(cap_rights_get(fd, &got) == 0);
	ATF_CHECK_MSG(cap_rights_contains(want, &got), "%s: rights added",
	    what);
	ATF_CHECK_MSG(cap_rights_contains(&got, want), "%s: rights missing",
	    what);
}

/* Each descriptor has exactly its listed rights, written out again here. */
ATF_TC_WITHOUT_HEAD(rights);
ATF_TC_BODY(rights, tc)
{
	struct sandbox sb;
	cap_rights_t want;
	uint32_t fcntls;

	make_sandbox(&sb);
	ATF_REQUIRE_EQ(sandbox_limit(&sb), 0);
	cap_rights_init(&want, CAP_LOOKUP, CAP_CREATE, CAP_WRITE,
	    CAP_FTRUNCATE, CAP_READ, CAP_FSTAT, CAP_SEEK, CAP_FSYNC,
	    CAP_RENAMEAT_SOURCE, CAP_RENAMEAT_TARGET, CAP_UNLINKAT,
	    CAP_MKDIRAT);
	check_rights(sb.store, &want, "store");
	cap_rights_init(&want, CAP_ACCEPT, CAP_RECV, CAP_SEND,
	    CAP_GETSOCKOPT, CAP_EVENT);
	check_rights(sb.listen, &want, "client socket");
	cap_rights_init(&want, CAP_READ, CAP_FSTAT, CAP_FCNTL);
	check_rights(sb.conf[0], &want, "settings file");
	ATF_REQUIRE(cap_fcntls_get(sb.conf[0], &fcntls) == 0);
	ATF_CHECK_EQ(fcntls, CAP_FCNTL_GETFL);
}

static void
on_found(void *arg, const struct device_store_device *d __unused)
{
	(*(int *)arg)++;
}

static void
on_log(void *arg __unused, const char *file __unused,
    const char *what __unused)
{
}

/*
 * The sandboxed side: exit 0 if all works and all else is refused, or
 * the number of the step that went wrong.
 */
static int
inside(struct sandbox *sb, int go)
{
	static const uint8_t zero[LE_CRYPTO_KEY_SIZE];
	uint8_t x[LE_CRYPTO_P256_SIZE], y[LE_CRYPTO_P256_SIZE];
	uint8_t dh[LE_CRYPTO_P256_SIZE], mac[LE_CRYPTO_KEY_SIZE];
	struct device_store_device d;
	struct le_crypto_p256 *key;
	struct xucred xu;
	socklen_t len;
	char buf[64];
	u_int mode;
	FILE *f;
	int c, dir, n;

	if (sandbox_prepare() != 0)
		return (1);
	if (sandbox_limit(sb) != 0)
		return (2);
	if (sandbox_enter() != 0 || cap_getmode(&mode) != 0 || mode != 1)
		return (3);

	/* A client: accepted, its credentials read, a message each way. */
	if (write(go, "g", 1) != 1)
		return (10);
	if ((c = accept4(sb->listen, NULL, NULL, SOCK_CLOEXEC)) < 0)
		return (11);
	len = sizeof(xu);
	if (getsockopt(c, SOL_LOCAL, LOCAL_PEERCRED, &xu, &len) != 0 ||
	    xu.cr_uid != getuid())
		return (12);
	if (recv(c, buf, sizeof(buf), 0) != 5 || memcmp(buf, "hello", 5))
		return (13);
	if (send(c, "ok", 2, 0) != 2)
		return (14);
	close(c);

	/* The store: an adapter's directory, a device saved, read, forgotten. */
	if (mkdirat(sb->store, "adapter", 0700) != 0)
		return (20);
	if ((dir = openat(sb->store, "adapter", O_RDONLY | O_DIRECTORY |
	    O_CLOEXEC)) < 0)
		return (21);
	memset(&d, 0, sizeof(d));
	memcpy(d.addr, "\x06\x05\x04\x03\x02\x01", 6);
	d.transport = DEVICE_STORE_CLASSIC;
	device_store_new_id(d.id);
	if (device_store_save(dir, &d) != 0)
		return (22);
	n = 0;
	if (device_store_load(dir, getuid(), on_found, on_log, &n) != 1 ||
	    n != 1)
		return (23);
	if (device_store_forget(dir, d.id) != 0)
		return (24);
	close(dir);

	/* A settings file, read through stdio. */
	if ((f = fdopen(sb->conf[0], "r")) == NULL)
		return (30);
	if (fgets(buf, sizeof(buf), f) == NULL || strcmp(buf, CONF_TEXT))
		return (31);
	fclose(f);

	/* Pairing's cryptography. */
	if ((key = le_crypto_p256_generate()) == NULL)
		return (40);
	if (le_crypto_p256_public(key, x, y) != 0 ||
	    le_crypto_p256_dhkey(key, x, y, dh) != 0)
		return (41);
	le_crypto_p256_free(key);
	if (le_crypto_aes_cmac(zero, zero, sizeof(zero), mac) != 0)
		return (42);

	/* And what is refused. */
	if (open("/etc/passwd", O_RDONLY) >= 0 || errno != ECAPMODE)
		return (50);
	if (fchmod(sb->store, 0777) == 0 || errno != ENOTCAPABLE)
		return (51);
	if (openat(sb->store, "..", O_RDONLY) >= 0)
		return (52);
	if ((c = socket(AF_UNIX, SOCK_STREAM, 0)) >= 0) {
		struct sockaddr_un sun;

		memset(&sun, 0, sizeof(sun));
		sun.sun_family = AF_UNIX;
		strlcpy(sun.sun_path, "c.sock", sizeof(sun.sun_path));
		if (connect(c, (struct sockaddr *)&sun, sizeof(sun)) == 0)
			return (53);
		close(c);
	}
	return (0);
}

/* Inside capability mode: what bluetoothd needs works, the rest fails. */
ATF_TC_WITHOUT_HEAD(works_inside);
ATF_TC_BODY(works_inside, tc)
{
	struct sockaddr_un sun;
	struct sandbox sb;
	pid_t client, boxed;
	int p[2], status, c;
	char ch, buf[8];

	make_sandbox(&sb);
	ATF_REQUIRE(pipe(p) == 0);
	ATF_REQUIRE((client = fork()) >= 0);
	if (client == 0) {
		close(p[1]);
		if (read(p[0], &ch, 1) != 1)
			_exit(1);
		memset(&sun, 0, sizeof(sun));
		sun.sun_family = AF_UNIX;
		strlcpy(sun.sun_path, "c.sock", sizeof(sun.sun_path));
		if ((c = socket(AF_UNIX, SOCK_SEQPACKET, 0)) < 0 ||
		    connect(c, (struct sockaddr *)&sun, sizeof(sun)) != 0)
			_exit(2);
		if (send(c, "hello", 5, 0) != 5)
			_exit(3);
		if (recv(c, buf, sizeof(buf), 0) != 2 || memcmp(buf, "ok", 2))
			_exit(4);
		_exit(0);
	}
	close(p[0]);
	ATF_REQUIRE((boxed = fork()) >= 0);
	if (boxed == 0)
		_exit(inside(&sb, p[1]));
	/* Only the sandboxed side holds them, so a failure there frees the client. */
	close(p[1]);
	close(sb.listen);
	close(sb.store);
	close(sb.conf[0]);
	ATF_REQUIRE(waitpid(boxed, &status, 0) == boxed);
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "sandboxed side: step %d", WIFEXITED(status) ?
	    WEXITSTATUS(status) : -1);
	ATF_REQUIRE(waitpid(client, &status, 0) == client);
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "client: step %d", WIFEXITED(status) ? WEXITSTATUS(status) : -1);
}

/* A user or group of 0 is refused before anything is changed. */
ATF_TC_WITHOUT_HEAD(drop_zero);
ATF_TC_BODY(drop_zero, tc)
{
	uid_t uid;
	gid_t gid;

	uid = getuid();
	gid = getgid();
	ATF_CHECK_EQ(sandbox_drop(0, 27), EINVAL);
	ATF_CHECK_EQ(sandbox_drop(27, 0), EINVAL);
	ATF_CHECK_EQ(sandbox_drop(0, 0), EINVAL);
	ATF_CHECK(getuid() == uid && getgid() == gid);
}

/* Dropping to another user, which only root can do. */
ATF_TC_WITHOUT_HEAD(drop);
ATF_TC_BODY(drop, tc)
{
	pid_t pid;
	int status;

	if (geteuid() != 0)
		atf_tc_skip("needs root");
	ATF_REQUIRE((pid = fork()) >= 0);
	if (pid == 0) {
		gid_t groups[4];

		if (sandbox_drop(27, 27) != 0)
			_exit(1);
		if (getuid() != 27 || geteuid() != 27 || getgid() != 27 ||
		    getegid() != 27)
			_exit(2);
		if (getgroups(4, groups) != 1 || groups[0] != 27)
			_exit(3);
		if (setuid(0) == 0)
			_exit(4);
		_exit(0);
	}
	ATF_REQUIRE(waitpid(pid, &status, 0) == pid);
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "step %d", WIFEXITED(status) ? WEXITSTATUS(status) : -1);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, rights);
	ATF_TP_ADD_TC(tp, works_inside);
	ATF_TP_ADD_TC(tp, drop_zero);
	ATF_TP_ADD_TC(tp, drop);
	return (atf_no_error());
}
