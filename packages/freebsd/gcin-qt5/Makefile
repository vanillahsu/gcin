PORTREVISION=	0
PKGNAMESUFFIX=	-qt5

COMMENT=	Qt 5 input method module for gcin

LIB_DEPENDS=	libgcin-im-client.so:chinese/gcin
RUN_DEPENDS=	gcin>0:chinese/gcin

USES=		cmake gnome pkgconfig qt:5
USE_GNOME=	gtk30
USE_QT=		buildtools:build core gui qmake:build

BUILD_GCIN_LIST=	qt5
PLIST=		${.CURDIR}/pkg-plist
MASTERDIR=	${.CURDIR}/../gcin

.include "${MASTERDIR}/Makefile"
