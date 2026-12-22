PORTREVISION=	0
PKGNAMESUFFIX=	-chewing

COMMENT=	Chewing (libchewing) module for gcin

LIB_DEPENDS=	libchewing.so:chinese/libchewing
RUN_DEPENDS=	gcin>0:chinese/gcin

USE_GNOME=	gtk30

BUILD_GCIN_LIST=	chewing
PLIST=		${.CURDIR}/pkg-plist
MASTERDIR=	${.CURDIR}/../gcin

.include "${MASTERDIR}/Makefile"
