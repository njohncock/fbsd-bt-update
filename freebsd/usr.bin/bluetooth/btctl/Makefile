# btctl, bluetoothd's command-line client (docs/tasks.md, tracks C and E).

.include <src.opts.mk>

PROG=	btctl
SRCS=	btctl.c match.c
MAN=	btctl.1
LIBADD=	nv
# client_proto.h, shared with the daemon (code review, C4)
CFLAGS+=	-I${SRCTOP}/usr.sbin/bluetooth/bluetoothd

WARNS?=	6

HAS_TESTS=
SUBDIR.${MK_TESTS}=	tests

.include <bsd.prog.mk>
