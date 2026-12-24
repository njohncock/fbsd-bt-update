.include <src.opts.mk>

.PATH:	${.CURDIR:H}

.if ${MK_OPENSSL} != "no"
ATF_TESTS_C=	le_crypto_test
SRCS.le_crypto_test=	le_crypto_test.c le_crypto.c
ATF_TESTS_C+=	le_pairing_test
SRCS.le_pairing_test=	le_pairing_test.c le_pairing.c le_crypto.c
CFLAGS+=	-I${.CURDIR:H} -DOPENSSL_API_COMPAT=0x30000000L
LIBADD+=	crypto
.endif

WARNS?=		6

.include <bsd.test.mk>
