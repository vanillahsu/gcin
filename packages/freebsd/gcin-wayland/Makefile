PORTREVISION=	0
PKGNAMESUFFIX=	-wayland

COMMENT=	Native Wayland input-method-v2 bridge for gcin

LIB_DEPENDS=	libgcin-im-client.so:chinese/gcin \
		libwayland-client.so:graphics/wayland \
		libxkbcommon.so:x11/libxkbcommon
BUILD_DEPENDS=	wayland-scanner:graphics/wayland
RUN_DEPENDS=	gcin>0:chinese/gcin

USES=		cmake gnome pkgconfig xorg
USE_GNOME=	cairo pango
USE_XORG=	x11

BUILD_GCIN_LIST=	wayland
PLIST=		${.CURDIR}/pkg-plist
MASTERDIR=	${.CURDIR}/../gcin

.include "${MASTERDIR}/Makefile"
