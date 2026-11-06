// A plain Xlib XIM client. argv[1]: root | over
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc, char **argv) {
  printf("locale %s\n", setlocale(LC_ALL, ""));
  XSetLocaleModifiers("");
  Display *d = XOpenDisplay(NULL);
  Window w = XCreateSimpleWindow(d, DefaultRootWindow(d), 10, 10, 400, 80, 0, 0, 0xffffff);
  XStoreName(d, w, "gcinqt");
  XIM im = XOpenIM(d, NULL, NULL, NULL);
  printf("im %s\n", im ? "ok" : "NULL");
  if (!im) return 1;
  XIMStyles *st = NULL; XGetIMValues(im, XNQueryInputStyle, &st, NULL);
  for (int i = 0; st && i < st->count_styles; i++) printf("style %lx\n", st->supported_styles[i]);
  XIC ic;
  if (!strcmp(argv[1], "over")) {
    char **miss; int n; char *def;
    XFontSet fs = XCreateFontSet(d, "-*-*-medium-r-*-*-14-*-*-*-*-*-*-*", &miss, &n, &def);
    XPoint spot = {20, 20}; XRectangle area = {0, 0, 400, 80}, sa = {0, 60, 400, 20};
    XVaNestedList pa = XVaCreateNestedList(0, XNSpotLocation, &spot, XNArea, &area, XNForeground, 0L, XNBackground, 0xffffffL, XNLineSpace, 16, fs ? XNFontSet : NULL, fs, NULL);
    XVaNestedList sl = XVaCreateNestedList(0, XNArea, &sa, XNForeground, 0L, XNBackground, 0xffffffL, fs ? XNFontSet : NULL, fs, NULL);
    ic = XCreateIC(im, XNInputStyle, XIMPreeditPosition | XIMStatusNothing, XNClientWindow, w, XNFocusWindow, w, XNPreeditAttributes, pa, XNStatusAttributes, sl, NULL);
    printf("ic-over %s\n", ic ? "ok" : "NULL");
    if (ic) { spot.x = 50; pa = XVaCreateNestedList(0, XNSpotLocation, &spot, NULL); char *bad = XSetICValues(ic, XNPreeditAttributes, pa, NULL); printf("set %s\n", bad ? bad : "ok"); XFree(pa); }
  } else {
    ic = XCreateIC(im, XNInputStyle, XIMPreeditNothing | XIMStatusNothing, XNClientWindow, w, XNFocusWindow, w, NULL);
    printf("ic-root %s\n", ic ? "ok" : "NULL");
  }
  if (!ic) return 1;
  unsigned long fev = 0; XGetICValues(ic, XNFilterEvents, &fev, NULL);
  printf("filter %lx\n", fev); fflush(stdout);
  XSelectInput(d, w, KeyPressMask | KeyReleaseMask | FocusChangeMask | ExposureMask | fev);
  XMapWindow(d, w); XSetICFocus(ic);
  char all[4096] = "";
  FILE *f;
  for (;;) {
    XEvent e; XNextEvent(d, &e);
    if (XFilterEvent(&e, None)) continue;
    if (e.type == FocusIn) XSetICFocus(ic);
    if (e.type == KeyPress) {
      char b[256]; KeySym k; Status s;
      int n = Xutf8LookupString(ic, &e.xkey, b, sizeof b - 1, &k, &s);
      if (n > 0 && (s == XLookupChars || s == XLookupBoth) && b[0] != '\r') {
        b[n] = 0; strncat(all, b, sizeof all - strlen(all) - 1);
        if ((f = fopen(getenv("QTAPP_LOG"), "a"))) { fprintf(f, "LINE %s\n", all); fclose(f); }
      }
    }
  }
}
