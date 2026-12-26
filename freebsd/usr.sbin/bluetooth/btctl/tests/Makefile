# btctl's naming of devices (task E6a).

.PATH:	${.CURDIR:H}

CFLAGS+=	-I${.CURDIR:H}

ATF_TESTS_C=	match_test
SRCS.match_test=	match_test.c match.c

WARNS?=	6

.include <bsd.test.mk>
