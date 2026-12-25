# bluetoothd, for the first working mouse (docs/tasks.md, track C).

PROG=	bluetoothd
SRCS=	bluetoothd.c client.c daemon.c hid.c device_store.c le.c hci.c priv.c \
	le_pairing.c le_crypto.c hogp.c gatt.c att.c
MAN=

CFLAGS+=	-I${SRCTOP}/sys -DOPENSSL_API_COMPAT=0x30000000L
LIBADD=		bluetooth nv crypto

WARNS?=		6

.include <bsd.prog.mk>
