PORTREVISION=	0
PKGNAMESUFFIX=	-anthy

COMMENT=	Anthy (Japanese) module for gcin

LIB_DEPENDS=	libanthy-unicode.so:japanese/anthy-unicode
RUN_DEPENDS=	gcin>0:chinese/gcin

USE_GNOME=	gtk30

BUILD_GCIN_LIST=	anthy
PLIST=		${.CURDIR}/pkg-plist
MASTERDIR=	${.CURDIR}/../gcin

.include "${MASTERDIR}/Makefile"
