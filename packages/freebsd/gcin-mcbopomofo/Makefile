PORTREVISION=	0
PKGNAMESUFFIX=	-mcbopomofo

COMMENT=	McBopomofo module for gcin

LIB_DEPENDS=	libfmt.so:devel/libfmt \
		libicuuc.so:devel/icu \
		libjson-c.so:devel/json-c
RUN_DEPENDS=	gcin>0:chinese/gcin

USES=		cmake compiler:c++20-lang gnome pkgconfig
USE_GNOME=	gtk30
USE_GITHUB=	yes
GH_TUPLE=	openvanilla:fcitx5-mcbopomofo:faa4972:mcb/mcbopomofo-src

BUILD_GCIN_LIST=	mcbopomofo
PLIST=		${.CURDIR}/pkg-plist
MASTERDIR=	${.CURDIR}/../gcin

.include "${MASTERDIR}/Makefile"
