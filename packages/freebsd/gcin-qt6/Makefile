PORTREVISION=	0
PKGNAMESUFFIX=	-qt6

COMMENT=	Qt 6 input method module for gcin

LIB_DEPENDS=	libgcin-im-client.so:chinese/gcin
RUN_DEPENDS=	gcin>0:chinese/gcin

USES=		cmake gnome pkgconfig qt:6
USE_GNOME=	gtk30
USE_QT=		base

BUILD_GCIN_LIST=	qt6
PLIST=		${.CURDIR}/pkg-plist
MASTERDIR=	${.CURDIR}/../gcin

.include "${MASTERDIR}/Makefile"
