# bluetoothd, for the first working mouse (docs/tasks.md, track C).

.include <src.opts.mk>

PROG=	bluetoothd
SRCS=	bluetoothd.c client.c daemon.c hid.c device_store.c le.c hci.c priv.c \
	le_pairing.c le_crypto.c hogp.c gatt.c att.c
MAN=

CFLAGS+=	-I${SRCTOP}/sys -DOPENSSL_API_COMPAT=0x30000000L
LIBADD=		bluetooth nv crypto

# The privileged part runs as bluetoothd.casper, as syslogd does it.
.if ${MK_CASPER} != "no"
CFLAGS+=	-DWITH_CASPER
LIBADD+=	casper
.endif

WARNS?=		6

HAS_TESTS=
SUBDIR.${MK_TESTS}=	tests

.include <bsd.prog.mk>
