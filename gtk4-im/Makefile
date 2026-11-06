include ../config.mak

OBJS = gtkimcontextgcin.o
GTK4VER=$(shell pkg-config --variable=gtk_binary_version gtk4)
GTK4IM=gtk-4.0/$(GTK4VER)/immodules
GTKINC=`pkg-config --cflags gtk4`
LDFLAGS=`pkg-config --libs gtk4`
LDFLAGS+='-Wl,--as-needed'
IMMODULES=$(libdir)/$(GTK4IM)
# where GTK looks, which on Debian is not <prefix>/lib
IMMODULES_SYSTEM=$(DESTDIR)$(shell pkg-config --variable=libdir gtk4)/$(GTK4IM)

.SUFFIXES:	.c .o .E
CFLAGS = $(OPTFLAGS) $(GTKINC) -I../im-client -DUNIX=1

.c.o:
	$(CC) -c -fPIC $(CFLAGS) -o $@ $<

.c.E:
	$(CC) -E $(CFLAGS) -o $@ $<

# GIO only loads modules named lib*.so
all:	libim-gcin.so

libim-gcin.so:     $(OBJS) ../im-client/libgcin-im-client.so
	$(CC) $(gcc_ld_run_path) $(SO_FLAGS) $(OBJS) -L../im-client -lgcin-im-client -o $@ $(LDFLAGS)

clean:
	rm -f *.o *.so *~ core.* .depend *.E

install:
	if [ $(prefix) = /usr/local -o $(prefix) = /usr ]; then \
		install -d $(IMMODULES_SYSTEM); \
		install -m 755 libim-gcin.so $(IMMODULES_SYSTEM); \
	else \
		install -d $(IMMODULES); \
		install -m 755 libim-gcin.so $(IMMODULES); \
	fi

.depend:
	$(CC) $(CFLAGS) -MM *.c > $@

include .depend
