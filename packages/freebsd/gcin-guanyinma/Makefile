PORTREVISION=	0
PKGNAMESUFFIX=	-guanyinma

COMMENT=	Guanyinma module for gcin

LIB_DEPENDS=	libjson-c.so:devel/json-c \
		libsqlite3.so:databases/sqlite3
RUN_DEPENDS=	gcin>0:chinese/gcin

USES=		cargo cmake gnome pkgconfig
USE_GNOME=	gtk30

BUILD_GCIN_LIST=	guanyinma
PLIST=		${.CURDIR}/pkg-plist
MASTERDIR=	${.CURDIR}/../gcin

.include "${MASTERDIR}/Makefile"
