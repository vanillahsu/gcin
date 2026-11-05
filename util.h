void p_err(char *fmt,...);
void p_err_no_alert(char *fmt,...);
void p_err_use_dialog_process(char *exec);
void p_err_dialog(char *msg);
void box_warn(char *fmt,...);
char *sys_err_strA();

#if UNIX
u_char isX11();
#endif

#if DEBUG
void __gcin_dbg_(const char *fmt,...);
#if GCIN_MODULE
#define dbg(...) gmf.mf___gcin_dbg_(__VA_ARGS__)
#else
#define dbg(...) __gcin_dbg_(__VA_ARGS__)
#endif
#else
#define dbg(...) do {} while (0)
#endif
