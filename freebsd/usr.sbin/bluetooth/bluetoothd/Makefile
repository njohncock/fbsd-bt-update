# bluetoothd, for the first working mouse (docs/tasks.md, track C).

.include <src.opts.mk>

PROG=	bluetoothd
SRCS=	bluetoothd.c client.c daemon.c daemon_adapter.c daemon_attach.c \
	daemon_devices.c daemon_gatt.c daemon_pair.c hid.c hid_abilities.c \
	hid_release.c \
	device_store.c hcsecd_import.c le.c le_conn.c le_pair.c le_hid.c le_gatt.c hci.c \
	log.c priv.c sandbox.c stack.c le_sm.c \
	le_crypto.c hogp.c gatt.c att.c ad.c classic.c classic_pair.c classic_hid.c \
	clock.c evq.c sdp.c
MAN=	bluetoothd.8

CFLAGS+=	-I${SRCTOP}/sys -DOPENSSL_API_COMPAT=0x30000000L
LIBADD=		bluetooth nv crypto usbhid util

# The privileged part runs as bluetoothd.casper, as syslogd does it, and
# logs go through system.syslog, as rtsold does.
.if ${MK_CASPER} != "no"
CFLAGS+=	-DWITH_CASPER
LIBADD+=	casper cap_syslog
.endif

WARNS?=		6

HAS_TESTS=
SUBDIR.${MK_TESTS}=	tests

.include <bsd.prog.mk>
