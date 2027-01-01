.include <src.opts.mk>

.PATH:	${.CURDIR:H}

CFLAGS+=	-I${.CURDIR:H}

# A source used by several programs here is compiled once, so its
# CFLAGS.<file>.c hold for all of them: they must all want the same.

ATF_TESTS_C=	gatt_test
SRCS.gatt_test=	gatt_test.c simdev.c gatt.c att.c clock.c
ATF_TESTS_C+=	hogp_test
SRCS.hogp_test=	hogp_test.c simdev.c simmouse.c hogp.c gatt.c att.c \
		clock.c
ATF_TESTS_C+=	sdp_test
SRCS.sdp_test=	sdp_test.c sdp.c clock.c
CFLAGS.sdp_test.c+=	-DCLOCK_TESTING
ATF_TESTS_C+=	evq_test
SRCS.evq_test=	evq_test.c evq.c
ATF_TESTS_C+=	clock_test
SRCS.clock_test=	clock_test.c clock.c
# One clock object serves every test program here: its hooks for all.
CFLAGS.clock.c+=	-DCLOCK_TESTING
CFLAGS.gatt.c+=		-DGATT_TESTING
CFLAGS.gatt_test.c+=	-DGATT_TESTING
CFLAGS.clock_test.c+=	-DCLOCK_TESTING
# One evq object serves every test program here: its hook for all.
CFLAGS.evq.c+=	-DEVQ_TESTING
CFLAGS.evq_test.c+=	-DEVQ_TESTING
ATF_TESTS_C+=	hid_release_test
SRCS.hid_release_test=	hid_release_test.c hid_release.c hid_abilities.c
LIBADD.hid_release_test+=	usbhid
ATF_TESTS_C+=	device_store_test
SRCS.device_store_test=	device_store_test.c device_store.c
CFLAGS.device_store.c+=	-DDEVICE_STORE_TESTING
CFLAGS.device_store_test.c+=	-DDEVICE_STORE_TESTING
ATF_TESTS_C+=	hcsecd_test
SRCS.hcsecd_test=	hcsecd_test.c hcsecd_import.c
ATF_TESTS_C+=	priv_test
SRCS.priv_test=	priv_test.c priv.c
# priv.c with its Casper service (task E1), in every program that uses it.
CFLAGS.priv.c+=	-DPRIV_TESTING -DWITH_CASPER -I${SRCTOP}/sys
CFLAGS.priv_test.c+=	-DPRIV_TESTING -DWITH_CASPER -I${SRCTOP}/sys
LIBADD.priv_test+=	bluetooth nv casper util
ATF_TESTS_C+=	hci_test
SRCS.hci_test=	hci_test.c hci.c clock.c log.c
CFLAGS.hci.c+=	-DHCI_TESTING -I${SRCTOP}/sys
CFLAGS.hci_test.c+=	-DHCI_TESTING -DCLOCK_TESTING -I${SRCTOP}/sys
LIBADD.hci_test+=	bluetooth
# The daemon, with a fake engine in place of le.c.
ATF_TESTS_C+=	daemon_test
DAEMON_SRCS=	daemon.c daemon_adapter.c daemon_attach.c daemon_devices.c \
		daemon_gatt.c daemon_pair.c clock.c evq.c
SRCS.daemon_test=	daemon_test.c fake_le.c ${DAEMON_SRCS} hid.c \
			hid_release.c hid_abilities.c \
			device_store.c hcsecd_import.c log.c priv.c sdp.c
# The daemon's files, as one (daemon_impl.h); flags per file.
.for f in ${DAEMON_SRCS:R}
CFLAGS.${f}.c+=	-DDAEMON_TESTING -DHID_TESTING -I${SRCTOP}/sys
.endfor
CFLAGS.hid.c+=	-DHID_TESTING -I${SRCTOP}/sys
CFLAGS.daemon_test.c+=	-DDAEMON_TESTING -DHID_TESTING -DCLOCK_TESTING \
		-I${SRCTOP}/sys
CFLAGS.fake_le.c+=	-I${SRCTOP}/sys
LIBADD.daemon_test+=	bluetooth nv casper usbhid
# The client socket, with the real daemon and the fake engine.
ATF_TESTS_C+=	client_test
SRCS.client_test=	client_test.c fake_le.c client.c ${DAEMON_SRCS} \
			hid.c hid_release.c hid_abilities.c device_store.c \
			hcsecd_import.c log.c priv.c sdp.c
CFLAGS.client.c+=	-DCLIENT_TESTING -I${SRCTOP}/sys
CFLAGS.client_test.c+=	-DCLIENT_TESTING -DDAEMON_TESTING -DCLOCK_TESTING \
		-I${SRCTOP}/sys
LIBADD.client_test+=	bluetooth nv casper usbhid
# The Classic engine, with hci.c underneath (task G2a).
ATF_TESTS_C+=	classic_test
SRCS.classic_test=	classic_test.c classic.c classic_pair.c classic_hid.c ad.c \
			hci.c log.c priv.c clock.c evq.c sdp.c
CFLAGS.classic_hid.c+=	-DCLASSIC_TESTING -I${SRCTOP}/sys
CFLAGS.classic.c+=	-DCLASSIC_TESTING -DHCI_TESTING -I${SRCTOP}/sys
CFLAGS.classic_pair.c+=	-DCLASSIC_TESTING -DHCI_TESTING -I${SRCTOP}/sys
CFLAGS.classic_test.c+=	-DCLASSIC_TESTING -DHCI_TESTING -DCLOCK_TESTING \
		-I${SRCTOP}/sys
LIBADD.classic_test+=	bluetooth nv casper
# The other stack's daemons in the process list (task E4a).
ATF_TESTS_C+=	stack_test
SRCS.stack_test=	stack_test.c stack.c
CFLAGS.stack.c+=	-DSTACK_TESTING
CFLAGS.stack_test.c+=	-DSTACK_TESTING
LIBADD.stack_test+=	util

# Below, only the tests that need OpenSSL.
.if ${MK_OPENSSL} != "no"
# The engine pairs through le_sm.c, so it needs OpenSSL too.
ATF_TESTS_C+=	le_test
SRCS.le_test=	le_test.c smp_peer.c simdev.c simmouse.c le.c le_conn.c \
		le_pair.c le_hid.c le_gatt.c hci.c log.c priv.c le_sm.c \
		le_crypto.c hogp.c gatt.c att.c ad.c clock.c evq.c
# The engine's files, as one (le_impl.h); flags per file, as below.
.for f in le le_conn le_pair le_hid le_gatt
CFLAGS.${f}.c+=	-DLE_TESTING -DHCI_TESTING -I${SRCTOP}/sys
.endfor
CFLAGS.le_test.c+=	-DLE_TESTING -DHCI_TESTING -DCLOCK_TESTING \
		-I${SRCTOP}/sys -DOPENSSL_API_COMPAT=0x30000000L
LIBADD.le_test+=	bluetooth nv crypto casper
ATF_TESTS_C+=	le_crypto_test
SRCS.le_crypto_test=	le_crypto_test.c le_crypto.c
ATF_TESTS_C+=	le_sm_test
SRCS.le_sm_test=	le_sm_test.c smp_peer.c le_sm.c le_crypto.c \
			clock.c
LIBADD.le_sm_test+=		crypto
CFLAGS.le_crypto.c+=	-DOPENSSL_API_COMPAT=0x30000000L
CFLAGS.le_crypto_test.c+=	-DOPENSSL_API_COMPAT=0x30000000L
CFLAGS.le_sm_test.c+=		-DOPENSSL_API_COMPAT=0x30000000L
LIBADD.le_crypto_test+=	crypto
# The sandbox (task E2b), with the store and pairing's cryptography.
ATF_TESTS_C+=	sandbox_test
SRCS.sandbox_test=	sandbox_test.c sandbox.c device_store.c le_crypto.c
LIBADD.sandbox_test+=	crypto
.endif

WARNS?=		6

.include <bsd.test.mk>

# bsd.progs.mk builds the objects that several programs here share once,
# before it builds each program, and without dependency files: a changed
# header would leave them stale (docs/log.md, K332).  Every header they
# may read rebuilds them; more than they need, but none is missed.
.if !defined(_RECURSING_PROGS) && !empty(_PROGS_COMMON_OBJS)
${_PROGS_COMMON_OBJS}: ${.CURDIR:H}/*.h ${.CURDIR}/*.h \
	${SRCTOP}/sys/netgraph/bluetooth/include/*.h \
	${SRCTOP}/sys/dev/hid/bthid.h
.endif
