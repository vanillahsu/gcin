PORTREVISION=	0
PKGNAMESUFFIX=	-gtk3

COMMENT=	GTK 3 input method module for gcin

LIB_DEPENDS=	libgcin-im-client.so:chinese/gcin
RUN_DEPENDS=	gcin>0:chinese/gcin

USES=		cmake gnome pkgconfig xorg
USE_GNOME=	gtk30
USE_XORG=	x11

BUILD_GCIN_LIST=	gtk3
PLIST=		${.CURDIR}/pkg-plist
MASTERDIR=	${.CURDIR}/../gcin

.include "${MASTERDIR}/Makefile"
