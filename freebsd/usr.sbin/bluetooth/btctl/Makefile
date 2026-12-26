# btctl, bluetoothd's command-line client (docs/tasks.md, tracks C and E).

.include <src.opts.mk>

PROG=	btctl
SRCS=	btctl.c match.c
MAN=
LIBADD=	nv

WARNS?=	6

HAS_TESTS=
SUBDIR.${MK_TESTS}=	tests

.include <bsd.prog.mk>
