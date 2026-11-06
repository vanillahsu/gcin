#if UNIX
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <time.h>
#ifndef _XSERVER64
#define _XSERVER64
#endif
#else
#include <windows.h>
#include <winsock.h>
#endif
#include "os-dep.h"
#include "gcin.h"
#include "gcin-protocol.h"
#include "gcin-im-client.h"
#define DBG 0
static int flags_backup;

#if UNIX
Atom get_gcin_sockpath_atom(Display *dpy);
static void save_old_sigaction_single(int signo, struct sigaction *act)
{
  sigaction(signo, NULL, act);

  if (act->sa_handler != SIG_IGN) {
    signal(signo, SIG_IGN);
  }
}

static void restore_old_sigaction_single(int signo, struct sigaction *act)
{
  if (act->sa_handler != SIG_IGN)
    signal(signo, act->sa_handler);
}
char *get_gcin_im_srv_sock_path();
Atom get_gcin_addr_atom(Display *dpy);
#endif



#if UNIX
Window find_gcin_window(Display *dpy)
{
  Atom gcin_addr_atom = get_gcin_addr_atom(dpy);
  if (!gcin_addr_atom)
    return FALSE;
  return XGetSelectionOwner(dpy, gcin_addr_atom);
}
#else
HWND find_gcin_window()
{
  return FindWindowA(GCIN_WIN_NAME, NULL);
}
#endif


#if WIN32
#include <share.h>
#include <io.h>
#include <strsafe.h>

// bool sys_end_session;
static HWND serverWnd;

static bool start_gcin()
{
  int retried=0;
restart:
  serverWnd = find_gcin_window();
  if (!serverWnd) {
    if (retried < 10) {
	  if (!retried)
        win32exec("gcin.exe");

      Sleep(2000);
	  retried++;
      goto restart;
	} else {
      dbg("exec not found ?\n");
	}

	  MessageBoxA(NULL, "cannnot start gcin.exe", NULL, MB_OK);
	  return false;
  }

  dbg("serverwnd %x\n", serverWnd);
  return true;
}


#if SHARED_MEMORY

GCIN_SHM open_shm_client()
{
  if (!start_gcin())
	 return NULL;
  int port = SendMessageA(serverWnd, GCIN_PORT_MESSAGE, GetCurrentProcessId(), 0);

  return gcin_open_shm(serverWnd, port);
}

#else
static WCHAR *err_strw(DWORD dw)
{
	static WCHAR msgstr[128];
    LPVOID lpMsgBuf;

    FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER |
        FORMAT_MESSAGE_FROM_SYSTEM |
        FORMAT_MESSAGE_IGNORE_INSERTS,
        NULL,
        dw,
        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        (LPWSTR) &lpMsgBuf,
        0, NULL );

    // Display the error message and exit the process

    StringCchPrintfW(msgstr, ARRAYSIZE(msgstr), L"%d: %s", dw, lpMsgBuf);
	return msgstr;
}


static WCHAR *sys_err_strw()
{
	return err_strw(GetLastError());
}

HANDLE open_pipe_client()
{
  if (!start_gcin())
	 return NULL;
  int port = SendMessageA(serverWnd, GCIN_PORT_MESSAGE, 0, 0);

  dbg("port %d\n", port);

  char pipe_path[64];
  sprintf(pipe_path, GCIN_PIPE_PATH, port);
  dbg("pipe_path %s\n", pipe_path);

  HANDLE hPipe;

  int i;
  for(i=0;i<20;i++)
   {
      hPipe = CreateFileA(
         pipe_path,   // pipe name
         GENERIC_READ |  // read and write access
         GENERIC_WRITE,
         0,              // no sharing
         NULL,           // default security attributes
         OPEN_EXISTING,  // opens existing pipe
         0,              // default attributes
         NULL);          // no template file

   // Break if the pipe handle is valid.

      if (hPipe != INVALID_HANDLE_VALUE) {
		 dbg("connection established %x\n", hPipe);
         return hPipe;
	  }

      // Exit if an error other than ERROR_PIPE_BUSY occurs.
	  static bool opened = false;
      if (GetLastError() != ERROR_PIPE_BUSY) {
		 if (!opened) {
			opened = true;
			MessageBoxW(NULL, sys_err_strw(), L"Could not open gcin pipe", MB_OK|MB_ICONERROR);
		 }
         return NULL;
      }

      // All pipe instances are busy, so wait for 20 seconds.

      if (!WaitNamedPipeA(pipe_path, 2000)) {
         printf("Could not open pipe: 20 second wait timed out.");
         return NULL;
      }
   }

   MessageBoxA(NULL, "cannot connect to gcin.exe", NULL, MB_OK);

  return NULL;
}


#endif

#endif
#if UNIX
int is_special_user;
#endif

#if SHARED_MEMORY
GCIN_SHM gcin_open_shared_mem(int port);
#endif

static char execbin[]=GCIN_BIN_DIR"/gcin";

#if UNIX
// A stuck server must not freeze the application: give up on it, let the application
// handle its own keys, and leave the server alone for a while.
#define GCIN_SERVER_TIMEOUT_MS 3000
#define GCIN_RECONNECT_DELAY_S 10
static time_t server_timeout_time;

// A stuck server stops accepting, and connect() would then wait on its full backlog.
static int connect_unix(int fd, struct sockaddr *addr, int len)
{
  int flags = fcntl(fd, F_GETFL, 0);
  fcntl(fd, F_SETFL, flags|O_NONBLOCK);
  int r = connect(fd, addr, len);
  int err = errno;
  fcntl(fd, F_SETFL, flags);
  if (r < 0 && err == EAGAIN)
    time(&server_timeout_time);
  errno = err;
  return r;
}
#endif

static GCIN_client_handle *gcin_im_client_reopen(GCIN_client_handle *gcin_ch, Display *dpy)
{
#if WIN32
  char current_exec[80];
  if (GetModuleFileNameA(NULL, current_exec, sizeof(current_exec))) {
	  if (strstr(current_exec, "\\gcin.exe"))
		  return NULL;
  }
  int retried;
#endif

//  dbg("gcin_im_client_reopen\n");
  int dbg_msg = getenv("GCIN_CONNECT_MSG_ON") != NULL;
#if UNIX
  int sockfd=0;
  int servlen;
  char *addr=NULL;
  Server_IP_port srv_ip_port;
  u_char *pp=NULL;

  int uid = getuid();
  if (uid > 0 && uid < 500) {
    is_special_user = TRUE;
  }
#else
#if SHARED_MEMORY
  GCIN_SHM sockfd;
#else
  HANDLE sockfd;
#endif
#endif

  int tcp = FALSE;
  GCIN_client_handle *handle;
  int rstatus;

//  dbg("gcin_im_client_reopen\n");
#if UNIX
  // without an X display there is no window to find the server by
  if (!dpy || !isX11()) { // ubuntu wayland
	  dbg("wayland....\n");
	struct sockaddr_un serv_addr;
	bzero((char *) &serv_addr,sizeof(serv_addr));
	serv_addr.sun_family = AF_UNIX;
	char sock_path[128];

    get_gcin_im_srv_sock_path(sock_path, sizeof(sock_path));	     
    dbg("sock %s\n", sock_path);
	snprintf(serv_addr.sun_path, sizeof(serv_addr.sun_path), "%s", sock_path);
#ifdef SUN_LEN
	servlen = SUN_LEN(&serv_addr);
#else
	servlen = strlen(serv_addr.sun_path) + sizeof(serv_addr.sun_family);
#endif

	if ((sockfd = socket(AF_UNIX, SOCK_STREAM, 0)) < 0) {
		perror("cannot open socket");
		goto next;
	}
	
	if (connect_unix(sockfd, (struct sockaddr *)&serv_addr, servlen) < 0) {
		int connect_err = errno;
		close(sockfd);
		sockfd = 0;
		if (connect_err != EAGAIN && !is_special_user && !getenv("GCIN_IM_CLIENT_NO_AUTO_EXEC")) {
			dbg("connect failed ... try to start a new gcin server %s\n", execbin);
			int pid;
			if ((pid=fork())==0) {
				putenv("GCIN_DAEMON=");
				execl(execbin, "gcin", NULL);
				// still the application's process, which must not carry on as a copy
				perror(execbin);
				_exit(127);
			} else {
				int status;
				// gcin will daemon()
				waitpid(pid, &status, 0);
			}		
			
			sleep(3);
			if ((sockfd = socket(AF_UNIX, SOCK_STREAM, 0)) < 0) {
				perror("cannot open socket");				
				sockfd = 0;				
			}					
		}		 
	}
	dbg("sockfd:%d\n", sockfd);
	goto next;	
  }

  Atom gcin_addr_atom = get_gcin_addr_atom(dpy);
  Window gcin_win = None;


#define MAX_TRY 3
  int loop;

  if (!is_special_user)
  for(loop=0; loop < MAX_TRY; loop++) {
    if ((gcin_win=find_gcin_window(dpy))!=None || getenv("GCIN_IM_CLIENT_NO_AUTO_EXEC"))
      break;
    static time_t exec_time;

    if (time(NULL) - exec_time > 1 /* && count < 5 */) {
      time(&exec_time);
      dbg("XGetSelectionOwner: old version of gcin or gcin is not running ??\n");
//      static char execbin[]=GCIN_BIN_DIR"/gcin";
      dbg("... try to start a new gcin server %s\n", execbin);

      int pid;

      if ((pid=fork())==0) {
        putenv("GCIN_DAEMON=");
        execl(execbin, "gcin", NULL);
        // still the application's process, which must not carry on as a copy
        perror(execbin);
        _exit(127);
      } else {
        int status;
        // gcin will daemon()
        waitpid(pid, &status, 0);
      }
    }
  }

  if (loop == MAX_TRY || gcin_win == None) {
    goto next;
  }

  Atom actual_type;
  int actual_format;
  u_long nitems,bytes_after;
  char *message_sock = NULL;
  Atom gcin_sockpath_atom = get_gcin_sockpath_atom(dpy);

//  printf("gcin_sockpath_atom %d\n", gcin_sockpath_atom);

  if (!gcin_sockpath_atom || XGetWindowProperty(dpy, gcin_win, gcin_sockpath_atom, 0, 64,
     False, AnyPropertyType, &actual_type, &actual_format,
     &nitems,&bytes_after,(u_char **)&message_sock) != Success) {
#if DBG || 1
    dbg("XGetWindowProperty 2: old version of gcin or gcin is not running ??\n");
#endif
    goto next;
  }

  Server_sock_path srv_sock_path;
  srv_sock_path.sock_path[0] = 0;
  if (message_sock && nitems >= sizeof(srv_sock_path)) {
    memcpy(&srv_sock_path, message_sock, sizeof(srv_sock_path));
    srv_sock_path.sock_path[sizeof(srv_sock_path.sock_path)-1] = 0;
    XFree(message_sock);
  } else {
    if (message_sock)
      XFree(message_sock);
    goto next;
  }

  struct sockaddr_un serv_addr;
  bzero((char *) &serv_addr,sizeof(serv_addr));
  serv_addr.sun_family = AF_UNIX;
  char sock_path[128];

  if (srv_sock_path.sock_path[0]) {
    strcpy(sock_path, srv_sock_path.sock_path);
  }
  else {
    get_gcin_im_srv_sock_path(sock_path, sizeof(sock_path));
  }

  addr = sock_path;
  snprintf(serv_addr.sun_path, sizeof(serv_addr.sun_path), "%s", sock_path);
#ifdef SUN_LEN
  servlen = SUN_LEN(&serv_addr);
#else
  servlen = strlen(serv_addr.sun_path) + sizeof(serv_addr.sun_family);
#endif

  if ((sockfd = socket(AF_UNIX, SOCK_STREAM, 0)) < 0) {
    perror("cannot open socket");
    goto tcp;
  }

  if (connect_unix(sockfd, (struct sockaddr *)&serv_addr, servlen) < 0) {
    close(sockfd);
    sockfd = 0;
    goto tcp;
  }

  if (dbg_msg)
    dbg("connected to unix socket addr %s\n", sock_path);
  goto next;

  char *message;

tcp:
  message = NULL;

  if (!gcin_addr_atom || XGetWindowProperty(dpy, gcin_win, gcin_addr_atom, 0, 64,
     False, AnyPropertyType, &actual_type, &actual_format,
     &nitems,&bytes_after,(u_char **)&message) != Success) {
#if DBG || 1
    dbg("XGetWindowProperty: old version of gcin or gcin is not running ??\n");
#endif
    goto next;
  }

  if (message && nitems >= sizeof(srv_ip_port)) {
    memcpy(&srv_ip_port, message, sizeof(srv_ip_port));
    XFree(message);
  } else {
    if (message)
      XFree(message);
    goto next;
  }


//  dbg("im server tcp port %d\n", ntohs(srv_ip_port.port));

  struct sockaddr_in in_serv_addr;
  bzero((char *) &in_serv_addr, sizeof(in_serv_addr));

  in_serv_addr.sin_family = AF_INET;
  in_serv_addr.sin_addr.s_addr = srv_ip_port.ip;
  in_serv_addr.sin_port = srv_ip_port.port;
  servlen = sizeof(in_serv_addr);


  if ((sockfd = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
      perror("cannot open socket");
      goto next;
  }

  dbg("sock %d\n", sockfd);

  if (connect(sockfd, (struct sockaddr *)&in_serv_addr, servlen) < 0) {
    dbg("gcin_im_client_open cannot open: ") ;
    perror("");
    close(sockfd);
    sockfd = 0;
    goto next;
  }

  pp = (u_char *)&srv_ip_port.ip;
  if (dbg_msg)
    dbg("gcin client connected to server %d.%d.%d.%d:%d\n",
        pp[0], pp[1], pp[2], pp[3], ntohs(srv_ip_port.port));
#else
#if SHARED_MEMORY
	sockfd = open_shm_client();
#else
	sockfd = open_pipe_client();
#endif
#endif // UNIX

  tcp = TRUE;

next:
  if (!gcin_ch)
    handle = tzmalloc(GCIN_client_handle, 1);
  else {
    handle = gcin_ch;
  }

  if (sockfd < 0)
    sockfd = 0;

  if (sockfd > 0) {
    handle->fd = sockfd;
#if UNIX
    if (tcp) {
      if (!handle->passwd)
        handle->passwd = malloc(sizeof(GCIN_PASSWD));
      memcpy(handle->passwd, &srv_ip_port.passwd, sizeof(srv_ip_port.passwd));
    } else {
      if (handle->passwd) {
        free(handle->passwd); handle->passwd = NULL;
      }
    }
#else
#if !SHARED_MEMORY
	DWORD rn;
	ReadFile(sockfd, &handle->server_idx, sizeof(int), &rn, NULL);
//	dbg("server_idx %d\n", handle->server_idx);
#endif
#endif
  }

  if (handle->fd)  {
    if (BITON(handle->flag, FLAG_GCIN_client_handle_has_focus))
      gcin_im_client_focus_in(handle);

    gcin_im_client_set_flags(handle, flags_backup, &rstatus);
  }

  return handle;
}


static void validate_handle(GCIN_client_handle *gcin_ch)
{
  if (gcin_ch->fd > 0)
    return;
#if UNIX
  if (is_special_user)
    return;
  if (server_timeout_time && time(NULL) - server_timeout_time < GCIN_RECONNECT_DELAY_S)
    return;
#endif

  gcin_im_client_reopen(gcin_ch, gcin_ch->disp);
}


GCIN_client_handle *gcin_im_client_open(Display *disp)
{
//  dbg("gcin_im_client_open\n");
  GCIN_client_handle *handle = gcin_im_client_reopen(NULL,  disp);
  handle->disp = disp;
  return handle;
}

void gcin_im_client_close(GCIN_client_handle *handle)
{
  if (!handle)
    return;

  if (handle->fd > 0)
#if WIN32
#if SHARED_MEMORY
	SendMessageA(serverWnd, GCIN_CLIENT_MESSAGE_CLOSE, handle->fd->port, NULL);
    gcin_shm_close(handle->fd);
#else
	CloseHandle((HANDLE)handle->fd);
#endif
#else
    close(handle->fd);
#endif
#if UNIX
  free(handle->passwd);
#endif
  free(handle);
}


static void send_req_msg(GCIN_client_handle *handle)
{
#if WIN32
#if SHARED_MEMORY
	SendMessageA(serverWnd, GCIN_CLIENT_MESSAGE_REQ, handle->fd->port, NULL);
#else
#if 1
	PostMessageA(serverWnd, GCIN_CLIENT_MESSAGE_REQ, handle->server_idx, NULL);
#else
	SendMessageA(serverWnd, GCIN_CLIENT_MESSAGE_REQ, handle->server_idx, NULL);
#endif
#endif
#endif
}

static int gen_req(GCIN_client_handle *handle, u_int req_no, GCIN_req *req)
{
#if WIN32
  if (req_no  & (GCIN_req_key_press|GCIN_req_key_release|GCIN_req_test_key_press|GCIN_req_test_key_release)) {
//    dbg("gen_req validate\n");
	validate_handle(handle);
  }
#else
  validate_handle(handle);
#endif

  if (!handle->fd)
    return 0;

  handle->seq++;

  bzero(req, sizeof(GCIN_req));

  req->req_no = req_no;
  to_gcin_endian_4(&req->req_no);

  req->client_win = handle->client_win;
  to_gcin_endian_4(&req->client_win);

  req->input_style = handle->input_style;
  to_gcin_endian_4(&req->input_style);

  req->spot_location.x = handle->spot_location.x;
  req->spot_location.y = handle->spot_location.y;
  to_gcin_endian_2(&req->spot_location.x);
  to_gcin_endian_2(&req->spot_location.y);

#if SHARED_MEMORY
  gcin_start_shm_write(handle->fd);
#endif
  return 1;
}

static void error_proc(GCIN_client_handle *handle, char *msg)
{
  if (!handle->fd)
    return;

  perror(msg);
#if WIN32
#if SHARED_MEMROY
  gcin_shm_close(handle->fd);
#else
  CloseHandle(handle->fd);
#endif
#else
  close(handle->fd);
#endif
  handle->fd = 0;
#if WIN32
  Sleep(100);
#else
  usleep(100000);
#endif
}


#define GCIN_MAX_REPLY_LEN (1024 * 1024)

#if WIN32
static int handle_read(GCIN_client_handle *handle, void *ptr, int N)
{
#if SHARED_MEMORY
  gcin_shm_read(handle->fd, ptr, N);
  return N;
#else
  BOOL r;
  HANDLE fd = handle->fd;

  if (!fd)
    return 0;
  int trN=0, loop=0;
  int n = N;

  while (n > 0 && loop < 10) {
    DWORD bytes = 0;
    for(int l=0;l < 1000; l++) {
       bytes = 0;
       if (PeekNamedPipe(fd, NULL, 0, NULL, &bytes, NULL)) {
//         dbg("bytes %d\n", bytes);
       } else
         dbg("PeekNamedPipe failed %s", sys_err_strA());

       if (bytes > 0)
         break;

       Sleep(10);
     }

     if (!bytes) {
	   dbg("no data\n");
       return -1;
	 }

	dbg("bytes %d %d\n", n, bytes);

	if (bytes > n)
		bytes = n;

    DWORD rn;
    r = ReadFile(fd, (char *)ptr, bytes, &rn, 0);

    if (!r)
	  return -1;

	n-=rn;
	trN+=rn;
	ptr = (char *)ptr + rn;
	loop++;
  }

  if (trN != N) {
	dbg("trN != N %d,%d\n", trN, N);
	return -1;
  }
  return trN;
#endif
}
#else
typedef struct {
  struct sigaction apipe;
} SAVE_ACT;
static void save_old_sigaction(SAVE_ACT *save_act)
{
  save_old_sigaction_single(SIGPIPE, &save_act->apipe);
}
static void restore_old_sigaction(SAVE_ACT *save_act)
{
  restore_old_sigaction_single(SIGPIPE, &save_act->apipe);
}


static int now_ms()
{
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static gboolean wait_fd(int fd, short events, int deadline)
{
  struct pollfd pfd;
  pfd.fd = fd;
  pfd.events = events;

  for(;;) {
    int left = deadline - now_ms();
    int r = poll(&pfd, 1, left > 0 ? left : 0);
    if (r > 0)
      return TRUE;
    if (r < 0 && errno == EINTR)
      continue;
    if (!r) {
      time(&server_timeout_time);
      errno = ETIMEDOUT;
    }
    return FALSE;
  }
}

static int handle_read(GCIN_client_handle *handle, void *ptr, int n)
{
  int fd = handle->fd;

  if (!fd)
    return 0;

  SAVE_ACT save_act;
  save_old_sigaction(&save_act);

  int deadline = now_ms() + GCIN_SERVER_TIMEOUT_MS;

  // A reply can arrive in pieces, and the cipher assumes all n bytes are here.
  int r = 0;
  while (r < n) {
    if (!wait_fd(fd, POLLIN, deadline)) {
      r = -1;
      break;
    }
    int rn = read(fd, (char *)ptr + r, n - r);
    if (rn < 0 && errno == EINTR)
      continue;
    if (rn <= 0) {
      r = rn;
      break;
    }
    r += rn;
  }

#if (DBG || 1)
  if (r < 0)
    perror("handle_read");
#endif

  restore_old_sigaction(&save_act);

  if (r<=0)
    return r;
  if (handle->passwd)
    __gcin_enc_mem((u_char *)ptr, n, handle->passwd, &handle->passwd->seed);
  return r;
}
#endif


#if WIN32
static int handle_write(GCIN_client_handle *handle, void *ptr, int n)
{
#if SHARED_MEMORY
  gcin_shm_write(handle->fd, ptr, n);
  return n;
#else
  BOOL r;
  char *tmp;
  HANDLE fd = (HANDLE)handle->fd;

  if (!fd)
    return 0;

  tmp = (char *)malloc(n);
  memcpy(tmp, ptr, n);

  DWORD wn;
  r =  WriteFile(fd, tmp, n, &wn, NULL);
  free(tmp);
  if (!r)
	  return -1;
  return wn;
#endif
}
#else
static int handle_write(GCIN_client_handle *handle, void *ptr, int n)
{
  int fd = handle->fd;

  if (!fd)
    return 0;

  u_char *tmp = malloc(n);
  memcpy(tmp, ptr, n);

  if (handle->passwd)
    __gcin_enc_mem(tmp, n, handle->passwd, &handle->passwd->seed);

  SAVE_ACT save_act;
#if 1
  save_old_sigaction(&save_act);
#endif
  int r = wait_fd(fd, POLLOUT, now_ms() + GCIN_SERVER_TIMEOUT_MS) ? write(fd, tmp, n) : -1;
#if 1
  restore_old_sigaction(&save_act);
#endif
  free(tmp);

  return r;
}
#endif


void gcin_im_client_focus_in(GCIN_client_handle *handle)
{
  if (!handle)
    return;
#if UNIX
  if (is_special_user)
    return;
#endif

  GCIN_req req;
//  dbg("gcin_im_client_focus_in\n");
  handle->flag |= FLAG_GCIN_client_handle_has_focus;

  if (!gen_req(handle, GCIN_req_focus_in, &req))
    return;

  if (handle_write(handle, &req, sizeof(req)) <=0) {
    error_proc(handle,"gcin_im_client_focus_in error");
  }
  send_req_msg(handle);

  gcin_im_client_set_cursor_location(handle, handle->spot_location.x,
     handle->spot_location.y);
}


void gcin_im_client_focus_out(GCIN_client_handle *handle)
{
  if (!handle)
    return;
#if UNIX
  if (is_special_user)
    return;
#endif

  GCIN_req req;
//  dbg("gcin_im_client_focus_out\n");
  handle->flag &= ~FLAG_GCIN_client_handle_has_focus;

  if (!gen_req(handle, GCIN_req_focus_out, &req))
    return;

  if (handle_write(handle, &req, sizeof(req)) <=0) {
    error_proc(handle,"gcin_im_client_focus_out error");
  }

  send_req_msg(handle);
}

#if UNIX
void gcin_im_client_focus_out2(GCIN_client_handle *handle, char **rstr)
{
  GCIN_req req;
  GCIN_reply reply;

  if (rstr)
    *rstr = NULL;

  if (!handle)
    return;

#if UNIX
  if (is_special_user)
    return;
#endif

#if DBG
  dbg("gcin_im_client_focus_out2\n");
#endif
  handle->flag &= ~FLAG_GCIN_client_handle_has_focus;

  if (!gen_req(handle, GCIN_req_focus_out2, &req))
    return;

  if (handle_write(handle, &req, sizeof(req)) <=0) {
    error_proc(handle,"gcin_im_client_focus_out error");
  }

  bzero(&reply, sizeof(reply));
  if (handle_read(handle, &reply, sizeof(reply)) <=0) {
    error_proc(handle, "cannot read reply from gcin server");
    return;
  }

  to_gcin_endian_4(&reply.datalen);
  to_gcin_endian_4(&reply.flag);

  if (reply.datalen > GCIN_MAX_REPLY_LEN) {
    error_proc(handle, "bad reply length from gcin server");
    return;
  }

  if (reply.datalen > 0) {
    *rstr = (char *)malloc(reply.datalen);
    if (handle_read(handle, *rstr, reply.datalen) <= 0) {
      free(*rstr); *rstr = NULL;
      error_proc(handle, "cannot read reply str from gcin server");
      return;
    }
    (*rstr)[reply.datalen-1] = 0;
  }

//  dbg("gcin_im_client_forward_key_event %x\n", reply.flag);

  return;
}
#endif

static int gcin_im_client_forward_key_event(GCIN_client_handle *handle,
                                          GCIN_req_t event_type,
                                          KeySym key, u_int state,
                                          char **rstr)
{
  GCIN_reply reply;
  GCIN_req req;

  *rstr = NULL;
#if UNIX
  if (is_special_user)
    return 0;
#endif

  if (!gen_req(handle, event_type, &req))
    return 0;

  req.keyeve.key = key;
  to_gcin_endian_4(&req.keyeve.key);
  req.keyeve.state = state;
  to_gcin_endian_4(&req.keyeve.state);


  if (handle_write(handle, &req, sizeof(req)) <= 0) {
    error_proc(handle, "cannot write to gcin server");
    return FALSE;
  }
  send_req_msg(handle);


#if SHARED_MEMORY
  gcin_start_shm_read(handle->fd);
#endif
  bzero(&reply, sizeof(reply));
  if (handle_read(handle, &reply, sizeof(reply)) <=0) {
    error_proc(handle, "cannot read reply from gcin server");
    return FALSE;
  }

  to_gcin_endian_4(&reply.datalen);
  to_gcin_endian_4(&reply.flag);

  if (reply.datalen > GCIN_MAX_REPLY_LEN) {
    error_proc(handle, "bad reply length from gcin server");
    return FALSE;
  }

  if (reply.datalen > 0) {
    *rstr = (char *)malloc(reply.datalen);
    if (handle_read(handle, *rstr, reply.datalen) <= 0) {
      free(*rstr); *rstr = NULL;
      error_proc(handle, "cannot read reply str from gcin server");
      return FALSE;
    }
    (*rstr)[reply.datalen-1] = 0;
  }

//  dbg("gcin_im_client_forward_key_event %x\n", reply.flag);

  return reply.flag;
}


// return TRUE if the key is accepted
int gcin_im_client_forward_key_press(GCIN_client_handle *handle,
                                          KeySym key, u_int state,
                                          char **rstr)
{
  int flag;
  if (!handle)
    return 0;
  // in case client didn't send focus in event
  if (!BITON(handle->flag, FLAG_GCIN_client_handle_has_focus)) {
    gcin_im_client_focus_in(handle);
    handle->flag |= FLAG_GCIN_client_handle_has_focus;
    gcin_im_client_set_cursor_location(handle, handle->spot_location.x,
       handle->spot_location.y);
  }

//  dbg("gcin_im_client_forward_key_press\n");
  flag = gcin_im_client_forward_key_event(
             handle, GCIN_req_key_press, key, state, rstr);

  return ((flag & GCIN_reply_key_processed) !=0);
}


// return TRUE if the key is accepted
int gcin_im_client_forward_key_release(GCIN_client_handle *handle,
                                          KeySym key, u_int state,
                                          char **rstr)
{
  int flag;
  if (!handle)
    return 0;
  handle->flag |= FLAG_GCIN_client_handle_has_focus;
//  dbg("gcin_im_client_forward_key_release\n");
  flag = gcin_im_client_forward_key_event(
             handle, GCIN_req_key_release, key, state, rstr);
  return ((flag & GCIN_reply_key_processed) !=0);
}


void gcin_im_client_set_cursor_location(GCIN_client_handle *handle, int x, int y)
{
  if (!handle)
    return;
#if UNIX
  if (is_special_user)
    return;
#endif

//  dbg("gcin_im_client_set_cursor_location %d   %d,%d\n", handle->flag, x, y);

  GCIN_req req;
  handle->spot_location.x = x;
  handle->spot_location.y = y;

  if (!BITON(handle->flag, FLAG_GCIN_client_handle_has_focus))
    return;

  if (!gen_req(handle, GCIN_req_set_cursor_location, &req))
    return;

  if (handle_write(handle, &req, sizeof(req)) <=0) {
    error_proc(handle,"gcin_im_client_set_cursor_location error");
  }
  send_req_msg(handle);
}

// in win32, if win is NULL, this means gcin_im_client_set_cursor_location(x,y) is screen position
void gcin_im_client_set_window(GCIN_client_handle *handle, Window win)
{
  if (!handle)
    return;
//  dbg("gcin_im_client_set_window %x\n", win);

#if UNIX
  if (is_special_user)
    return;
  if (!win)
    return;
#endif
  handle->client_win = win;

// For chrome
//  gcin_im_client_set_cursor_location(handle, handle->spot_location.x, handle->spot_location.y);
}

void gcin_im_client_set_flags(GCIN_client_handle *handle, int flags, int *ret_flag)
{
  GCIN_req req;

#if DBG
  dbg("gcin_im_client_set_flags\n");
#endif

  if (!handle)
    return;

#if UNIX
  if (is_special_user)
    return;
#endif

  if (!gen_req(handle, GCIN_req_set_flags, &req))
    return;

  req.flag |= flags;

  flags_backup = req.flag;

#if DBG
  dbg("gcin_im_client_set_flags b\n");
#endif

  if (handle_write(handle, &req, sizeof(req)) <=0) {
    error_proc(handle,"gcin_im_client_set_flags error");
  }
  send_req_msg(handle);

#if DBG
  dbg("gcin_im_client_set_flags c\n");
#endif

#if SHARED_MEMORY
  gcin_start_shm_read(handle->fd);
#endif

  if (handle_read(handle, ret_flag, sizeof(int)) <= 0) {
    error_proc(handle, "cannot read reply str from gcin server");
  }
}


void gcin_im_client_clear_flags(GCIN_client_handle *handle, int flags, int *ret_flag)
{
  GCIN_req req;

  if (!handle)
    return;

#if UNIX
  if (is_special_user)
    return;
#endif

  if (!gen_req(handle, GCIN_req_set_flags, &req))
    return;

  req.flag &= ~flags;

  flags_backup = req.flag;

  if (handle_write(handle, &req, sizeof(req)) <=0) {
    error_proc(handle,"gcin_im_client_set_flags error");
  }
  send_req_msg(handle);

#if SHARED_MEMORY
  gcin_start_shm_read(handle->fd);
#endif

  if (handle_read(handle, ret_flag, sizeof(int)) <= 0) {
    error_proc(handle, "cannot read reply str from gcin server");
  }
}


int gcin_im_client_get_preedit(GCIN_client_handle *handle, char **str, GCIN_PREEDIT_ATTR att[], int *cursor,int *sub_comp_len)
{
  *str=NULL;
  if (!handle)
    return 0;

#if UNIX
  if (is_special_user)
    return 0;
#endif

  int attN, tcursor, str_len;
#if DBG
  dbg("gcin_im_client_get_preedit\n");
#endif
  GCIN_req req;
  if (!gen_req(handle, GCIN_req_get_preedit, &req)) {
err_ret:
#if DBG
    dbg("aaaaaaaaaaaaa %x\n", str);
#endif
    if (cursor)
      *cursor=0;
    *str=strdup("");
    return 0;
  }

  if (handle_write(handle, &req, sizeof(req)) <=0) {
    error_proc(handle,"gcin_im_client_get_preedit error");
    goto err_ret;
  }
  send_req_msg(handle);

#if SHARED_MEMORY
  gcin_start_shm_read(handle->fd);
#endif

  str_len=-1; // str_len includes \0
  if (handle_read(handle, &str_len, sizeof(str_len))<=0)
    goto err_ret; // including \0

  // the caller's att[] has room for GCIN_PREEDIT_ATTR_MAX_N entries
  if (str_len <= 0 || str_len > GCIN_PREEDIT_MAX_STR) {
    error_proc(handle, "bad preedit length from gcin server");
    goto err_ret;
  }

  *str = (char *)malloc(str_len);

  if (handle_read(handle, *str, str_len)<=0) {
    free(*str);
    goto err_ret;
  }
  (*str)[str_len-1] = 0;
#if DBG
  dbg("gcin_im_client_get_preedit len:%d '%s' \n", str_len, *str);
#endif
  attN = -1;
  if (handle_read(handle, &attN, sizeof(attN))<=0) {
    free(*str);
    goto err_ret;
  }

  if (attN > GCIN_PREEDIT_ATTR_MAX_N) {
    error_proc(handle, "bad preedit attribute count from gcin server");
    free(*str);
    goto err_ret;
  }

  dbg("preedit str:%s attrN:%d\n", *str, attN);

  if (attN>0 && handle_read(handle, att, sizeof(GCIN_PREEDIT_ATTR)*attN)<=0) {
    free(*str);
    goto err_ret;
  }

  tcursor=0;
  if (handle_read(handle, &tcursor, sizeof(tcursor))<=0) {
    free(*str);
    goto err_ret;
  }

  if (cursor)
    *cursor = tcursor;


#if WIN32 || 1
  int tsub_comp_len;
  tsub_comp_len=0;
  if (handle_read(handle, &tsub_comp_len, sizeof(tsub_comp_len))<=0) {
    free(*str);
    goto err_ret;
  }
  if (sub_comp_len)
	*sub_comp_len = tsub_comp_len;
#endif

#if DBG
  dbg("jjjjjjjjj %d tcursor:%d\n", attN, tcursor);
#endif
  return attN;
}



void gcin_im_client_reset(GCIN_client_handle *handle)
{
  if (!handle)
    return;

#if UNIX
  if (is_special_user)
    return;
#endif

  GCIN_req req;
#if DBG
  dbg("gcin_im_client_reset\n");
#endif
  if (!gen_req(handle, GCIN_req_reset, &req))
    return;

  if (handle_write(handle, &req, sizeof(req)) <=0) {
    error_proc(handle,"gcin_im_client_reset error");
  }
  send_req_msg(handle);
}


void gcin_im_client_message(GCIN_client_handle *handle, char *message)
{
  GCIN_req req;
  short len;
#if DBG
  dbg("gcin_im_client_message\n");
#endif
  if (!gen_req(handle, GCIN_req_message, &req))
    return;

  if (handle_write(handle, &req, sizeof(req)) <=0) {
    error_proc(handle,"gcin_im_client_message error 1");
  }
  send_req_msg(handle);

  len = strlen(message)+1;
  if (handle_write(handle, &len, sizeof(len)) <=0) {
    error_proc(handle,"gcin_im_client_message error 2");
  }

  if (handle_write(handle, message, len) <=0) {
    error_proc(handle,"gcin_im_client_message error 2");
  }
}

#if WIN32
void gcin_im_client_set_tsin_pho_mode(GCIN_client_handle *handle, int pho_mode)
{
  dbg("gcin_im_client_set_tsin_pho_mode %d\n", pho_mode);
  if (!handle)
    return;

  GCIN_req req;
#if DBG
  dbg("gcin_im_client_reset\n");
#endif
  if (!gen_req(handle, GCIN_req_set_tsin_pho_mode, &req))
    return;

  req.flag = pho_mode;

  if (handle_write(handle, &req, sizeof(req)) <=0) {
    error_proc(handle,"gcin_im_client_reset error");
  }
  send_req_msg(handle);
}
#endif

#if TSF
bool gcin_im_client_key_eaten(GCIN_client_handle *handle, int press_release,
                                          KeySym key, u_int state)
{
  GCIN_reply reply;
  GCIN_req req;

  if (!gen_req(handle, press_release?GCIN_req_test_key_release:GCIN_req_test_key_press, &req))
    return 0;

  req.keyeve.key = key;
  to_gcin_endian_4(&req.keyeve.key);
  req.keyeve.state = state;
  to_gcin_endian_4(&req.keyeve.state);


  if (handle_write(handle, &req, sizeof(req)) <= 0) {
    error_proc(handle, "cannot write to gcin server");
    return FALSE;
  }
  send_req_msg(handle);

  bzero(&reply, sizeof(reply));
  if (handle_read(handle, &reply, sizeof(reply)) <=0) {
    error_proc(handle, "cannot read reply from gcin server");
    return FALSE;
  }

  to_gcin_endian_4(&reply.datalen);
  to_gcin_endian_4(&reply.flag);

  return (reply.flag & GCIN_reply_key_processed) > 0;
}
#endif
