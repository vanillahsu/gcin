include ../config.mak

INCS=-I../im-client -I/usr/include/X11 `pkg-config Qt6Core Qt6Gui --cflags`
MODVERSION=`pkg-config --modversion Qt6Gui`
INCS+=-I`pkg-config --variable=includedir Qt6Core`/QtCore/$(MODVERSION)
INCS+=-I`pkg-config --variable=includedir Qt6Gui`/QtGui/$(MODVERSION)
INCS+=-I`pkg-config --variable=includedir Qt6Gui`/QtGui/$(MODVERSION)/QtGui

CXXFLAGS=$(OPTFLAGS) $(INCS) -std=gnu++17 -Wall -D_REENTRANT -DUNIX=1 -fPIC -DQT6 -DQT_SHARED -DQT_IMMODULE -DPIC -DDEBUG="0$(GCIN_DEBUG)"
OBJS= moc_gcin-qt6.o gcin-qt6.o gcin-imcontext.o moc_qgcinplatforminputcontext.o
.SUFFIXES:	.c .cpp .a .so .E .h
LDFLAGS=-L../im-client -lgcin-im-client `pkg-config Qt6Core Qt6Gui --libs`

GCIN_QT6 = libgcinplatforminputcontextplugin.so

all:    $(GCIN_QT6)

.cpp.E:
	$(CXX) -E $(CXXFLAGS) $< > $@

moc_gcin-qt6.cpp:	gcin-qt6.h
	$(QT6_MOC) $(INCS) $< -o $@

moc_qgcinplatforminputcontext.cpp:	qgcinplatforminputcontext.h
	$(QT6_MOC) $(INCS) $< -o $@

$(GCIN_QT6): $(OBJS)
	export LD_RUN_PATH=$(gcinlibdir) ;\
	$(CXX) $(gcc_ld_run_path) -fno-exceptions -shared $(HARDEN_LDFLAGS) -o $@ $(OBJS) $(LDFLAGS)
	rm -f core.*
install:
	install -d $(DESTDIR)$(QT6_IM_DIR)
	install -m 755 $(GCIN_QT6) $(DESTDIR)$(QT6_IM_DIR)
clean:
	rm -f $(OBJS) $(GCIN_QT6) *~ core.* moc_*.cpp *.E .depend

.depend:
	$(CXX) $(CXXFLAGS) -MM *.cpp > $@

include .depend
