#include <errno.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include <string.h>
#include "gcin.h"
#include "gcin-protocol.h"
#include "gcin-im-client.h"
#include "im-srv.h"
#include <gtk/gtk.h>
#include "util.h"

#define DBG 0


GCIN_ENT *gcin_clients;
int gcin_clientsN;

void foreach_gcin_client_state(void (*fn)(ClientState *))
{
  int i;
  for(i=0; i < gcin_clientsN; i++)
    if (gcin_clients[i].cs)
      fn(gcin_clients[i].cs);
}

// Reads run on the main loop, where waiting for one client stalls input for
// every application, so never wait: keep what has arrived and return. The
// watch fires again when more does.

// returns 1:have need bytes  0:wait for more  -1:client is gone
static int rx_fill(int fd, int need)
{
  GCIN_ENT *ent = &gcin_clients[fd];

  while (ent->rx_n < need) {
    int rn = read(fd, ent->rx + ent->rx_n, need - ent->rx_n);

    if (rn > 0) {
      ent->rx_n += rn;
      continue;
    }

    if (rn < 0 && errno == EINTR)
      continue;

    if (rn < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
      return 0;

    return -1;
  }

  return 1;
}

// Only reads up to the end of one request. Anything queued after it keeps the
// socket readable, so the watch delivers it next.
// returns 1:req (and msg, for a message) is complete  0:wait  -1:drop the client
static int client_req_ready(int fd, GCIN_req *req, char *msg)
{
  GCIN_ENT *ent = &gcin_clients[fd];
  const int hdrN = sizeof(GCIN_req);
  short len;
  int r;

  if ((r = rx_fill(fd, hdrN)) <= 0)
    return r;

  // The cipher is a stream, so the header must be decrypted exactly once.
  if (!ent->rx_decrypted) {
    if (ent->type == Connection_type_tcp)
      __gcin_enc_mem(ent->rx, hdrN, &srv_ip_port.passwd, &ent->seed);
    ent->rx_decrypted = TRUE;
  }

  memcpy(req, ent->rx, hdrN);

  u_int req_no = req->req_no;
  to_gcin_endian_4(&req_no);

  if (req_no == GCIN_req_message) {
    // only unix socket, no decrypt
    if (ent->type != Connection_type_unix)
      return -1;

    if ((r = rx_fill(fd, hdrN + sizeof(len))) <= 0)
      return r;

    memcpy(&len, ent->rx + hdrN, sizeof(len));

    // message should include '\0'
    if (len <= 0 || len >= GCIN_MAX_MESSAGE)
      return -1;

    if ((r = rx_fill(fd, hdrN + sizeof(len) + len)) <= 0)
      return r;

    memcpy(msg, ent->rx + hdrN + sizeof(len), len);
    msg[len] = 0;
  }

  ent->rx_n = 0;
  ent->rx_decrypted = FALSE;
  return 1;
}

extern GCIN_PASSWD my_passwd;

gboolean ProcessKeyPress(KeySym keysym, u_int kev_state);
gboolean ProcessTestKeyPress(KeySym keysym, u_int kev_state);
gboolean ProcessKeyRelease(KeySym keysym, u_int kev_state);
gboolean ProcessTestKeyRelease(KeySym keysym, u_int kev_state);
int gcin_FocusIn(ClientState *cs);
int gcin_FocusOut(ClientState *cs);
void update_in_win_pos();
void hide_in_win(ClientState *cs);
void init_state_chinese(ClientState *cs, gboolean tsin_pho_mode);
void clear_output_buffer();
void flush_edit_buffer();
int gcin_get_preedit(ClientState *cs, char *str, GCIN_PREEDIT_ATTR attr[], int *cursor, int *sub_comp_len);
int gcin_get_candidates(char *buf, int buf_size, int *highlight, int *flags);
void gcin_reset();
void dbg_time(char *fmt,...);

extern char *output_buffer;
extern int output_bufferN;

int write_enc(int fd, void *p, int n)
{
  if (!fd)
    return 0;

  if (n <= 0 || gcin_clients[fd].write_failed)
    return n <= 0 ? 0 : -1;

  unsigned char *tmp = (unsigned char *)malloc(n);
  if (!tmp) {
    gcin_clients[fd].write_failed = TRUE;
    return -1;
  }
  memcpy(tmp, p, n);
  if (gcin_clients[fd].type == Connection_type_tcp) {
    __gcin_enc_mem(tmp, n, &srv_ip_port.passwd, &gcin_clients[fd].seed);
  }

  int r;
  do {
    r = write(fd, tmp, n);
  } while (r < 0 && errno == EINTR);

  free(tmp);

  // Replies are small and clients read them before sending more, so a full
  // socket means the client stopped reading. Waiting for it would stall the
  // main loop, and a short write would corrupt its stream.
  if (r != n) {
    gcin_clients[fd].write_failed = TRUE;
    return -1;
  }

  return r;
}

#ifdef __cplusplus
extern "C" void gdk_input_remove	  (gint		     tag);
#endif

#include <pwd.h>

static void shutdown_client(int fd)
{
  dbg("client shutdown fd %d\n", fd);
  g_source_remove(gcin_clients[fd].tag);
  gcin_clients[fd].write_failed = FALSE;
  int idx = fd;

  if (gcin_clients[idx].cs == current_CS) {
    hide_in_win(current_CS);
    current_CS = NULL;
  }

dbg("llllll\n");

  free(gcin_clients[idx].cs);
  gcin_clients[idx].cs = NULL;
  g_io_channel_unref(gcin_clients[idx].channel);
  dbg("after g_object_unref\n");
  gcin_clients[idx].fd = 0;
  gcin_clients[idx].rx_n = 0;
  gcin_clients[idx].rx_decrypted = FALSE;

  close(fd);
}

void message_cb(char *message);
void save_CS_temp_to_current();
void disp_tray_icon();
void gcin_set_tsin_pho_mode(ClientState *cs, gboolean pho_mode);

void process_client_req(int fd)
{
  GCIN_req req;
#if DBG
  dbg("svr--> process_client_req %d\n", fd);
#endif

  char rx_msg[GCIN_MAX_MESSAGE];
  int rn = client_req_ready(fd, &req, rx_msg);

  if (!rn)
    return;

  if (rn <= 0) {
    shutdown_client(fd);
    return;
  }
  to_gcin_endian_4(&req.req_no);
  to_gcin_endian_4(&req.client_win);
  to_gcin_endian_4(&req.flag);
  to_gcin_endian_2(&req.spot_location.x);
  to_gcin_endian_2(&req.spot_location.y);

//  dbg("spot %d %d\n", req.spot_location.x, req.spot_location.y);

  ClientState *cs = gcin_clients[fd].cs;
  int new_cli = 0;
  if (!cs) {
    cs = gcin_clients[fd].cs = tzmalloc(ClientState, 1);
    new_cli = 1;
  }

  if (cs->client_win != req.client_win) {
    cs->client_win = req.client_win;
    cs->b_gcin_protocol = TRUE;
    cs->input_style = InputStyleOverSpot;
  }

  if (gcin_init_im_enabled && new_cli)
  {
    dbg("new_cli default_input_method:%d cs:%x\n", default_input_method, cs);
    if (!current_CS)
    {
      current_CS = cs;
      save_CS_temp_to_current();
    }

    init_state_chinese(cs, ini_tsin_pho_mode);
    disp_tray_icon();
  }

  if (!cs)
    p_err("bad cs\n");

  if (req.req_no != GCIN_req_message) {
    cs->spot_location.x = req.spot_location.x;
    cs->spot_location.y = req.spot_location.y;
  }

  gboolean status;
  GCIN_reply reply;
  bzero(&reply, sizeof(reply));

  switch (req.req_no) {
    case GCIN_req_key_press:
    case GCIN_req_key_release:
      current_CS = cs;
      save_CS_temp_to_current();

      to_gcin_endian_4(&req.keyeve.key);
      to_gcin_endian_4(&req.keyeve.state);

//	  dbg("serv key eve %x %x predit:%d\n",req.keyeve.key, req.keyeve.state, cs->use_preedit);

#if DBG
	  char *typ;
      typ="press";
#endif
#if 0
      if (req.req_no==GCIN_req_key_press)
        status = Process2KeyPress(req.keyeve.key, req.keyeve.state);
      else {
        status = Process2KeyRelease(req.keyeve.key, req.keyeve.state);
#else
      if (req.req_no==GCIN_req_key_press)
        status = ProcessKeyPress(req.keyeve.key, req.keyeve.state);
      else {
        status = ProcessKeyRelease(req.keyeve.key, req.keyeve.state);
#endif

#if DBG
        typ="rele";
#endif
      }

      if (status)
        reply.flag |= GCIN_reply_key_processed;
#if DBG
      dbg("%s srv flag:%x status:%d len:%d %x %c\n",typ, reply.flag, status, output_bufferN, req.keyeve.key,req.keyeve.key & 0x7f);
#endif
      int datalen;
      datalen = reply.datalen =
        output_bufferN ? output_bufferN + 1 : 0; // include '\0'
      to_gcin_endian_4(&reply.flag);
      to_gcin_endian_4(&reply.datalen);

#if SHARED_MEMORY
	  gcin_start_shm_write(fd);
#endif
      write_enc(fd, &reply, sizeof(reply));

//      dbg("server reply.flag %x\n", reply.flag);

      if (output_bufferN) {
        write_enc(fd, output_buffer, datalen);
        clear_output_buffer();
      }

      break;
    case GCIN_req_focus_in:
#if DBG
      dbg_time("GCIN_req_focus_in  %x %d %d\n",cs, cs->spot_location.x, cs->spot_location.y);
#endif
#if 1
      current_CS = cs;
#endif
      gcin_FocusIn(cs);
      break;
    case GCIN_req_focus_out:
#if DBG
      dbg_time("GCIN_req_focus_out  %x\n", cs);
#endif
      gcin_FocusOut(cs);
      break;
    case GCIN_req_focus_out2:
      {
#if DBG
      dbg_time("GCIN_req_focus_out2  %x\n", cs);
#endif
      if (gcin_FocusOut(cs))
        flush_edit_buffer();

      GCIN_reply reply;
      bzero(&reply, sizeof(reply));

      int datalen = reply.datalen =
        output_bufferN ? output_bufferN + 1 : 0; // include '\0'
      to_gcin_endian_4(&reply.flag);
      to_gcin_endian_4(&reply.datalen);
      write_enc(fd, &reply, sizeof(reply));

//      dbg("server reply.flag %x\n", reply.flag);

      if (output_bufferN) {
        write_enc(fd, output_buffer, datalen);
        clear_output_buffer();
      }
      }
      break;
    case GCIN_req_set_cursor_location:
#if DBG || 0
      dbg_time("set_cursor_location %p %d %d\n", cs,
         cs->spot_location.x, cs->spot_location.y);
#endif
      update_in_win_pos();
      break;
    case GCIN_req_set_flags:
#if DBG
      dbg("GCIN_req_set_flags\n");
#endif
      if (BITON(req.flag, FLAG_GCIN_client_handle_raise_window)) {
#if DBG
        dbg("********* raise * window\n");
#endif
        if (!gcin_pop_up_win)
          cs->b_raise_window = TRUE;
      }

	  if (req.flag & FLAG_GCIN_client_handle_use_preedit)
        cs->use_preedit = TRUE;
      if (req.flag & FLAG_GCIN_client_handle_no_popup)
        cs->no_popup = TRUE;

      int rflags;
      rflags = 0;
      if (gcin_pop_up_win)
        rflags = FLAG_GCIN_srv_ret_status_use_pop_up;
#if SHARED_MEMORY
	  gcin_start_shm_write(fd);
#endif
      write_enc(fd, &rflags, sizeof(rflags));
      break;
    case GCIN_req_get_preedit:
      {
#if DBG
      dbg("svr GCIN_req_get_preedit %x\n", cs);
#endif
      char str[GCIN_PREEDIT_MAX_STR];
      GCIN_PREEDIT_ATTR attr[GCIN_PREEDIT_ATTR_MAX_N];
      int cursor, sub_comp_len;
      int attrN = gcin_get_preedit(cs, str, attr, &cursor, &sub_comp_len);
      if (gcin_edit_display&(GCIN_EDIT_DISPLAY_BOTH|GCIN_EDIT_DISPLAY_OVER_THE_SPOT))
        cursor=0;
      if (gcin_edit_display&GCIN_EDIT_DISPLAY_OVER_THE_SPOT) {
        attrN=0;
        str[0]=0;
      }

#if SHARED_MEMORY
	  gcin_start_shm_write(fd);
#endif
      int len = strlen(str)+1; // including \0
      if (write_enc(fd, &len, sizeof(len)) < 0)
		  break;
      if (write_enc(fd, str, len) < 0)
		  break;
//      dbg("attrN:%d\n", attrN);
      if (write_enc(fd, &attrN, sizeof(attrN)) < 0)
		  break;
      if (attrN > 0) {
        if (write_enc(fd, attr, sizeof(GCIN_PREEDIT_ATTR)*attrN) < 0)
			break;
	  }
      if (write_enc(fd, &cursor, sizeof(cursor)) < 0)
		  break;
      if (write_enc(fd, &sub_comp_len, sizeof(sub_comp_len)) < 0)
		  break;
//      dbg("uuuuuuuuuuuuuuuuu len:%d %d cursor:%d\n", len, attrN, cursor);
      }
      break;
    case GCIN_req_get_candidates:
      {
        char str[GCIN_CAND_MAX_STR];
        int highlight = -1, flags = 0;
        int count = gcin_get_candidates(str, sizeof(str), &highlight, &flags);
        int len = count > 0 ? (int)strlen(str) + 1 : 0;
        if (write_enc(fd, &count, sizeof(count)) < 0)
          break;
        if (write_enc(fd, &highlight, sizeof(highlight)) < 0)
          break;
        if (write_enc(fd, &flags, sizeof(flags)) < 0)
          break;
        if (write_enc(fd, &len, sizeof(len)) < 0)
          break;
        if (len > 0 && write_enc(fd, str, len) < 0)
          break;
      }
      break;
    case GCIN_req_reset:
#if DBG
      dbg("GCIN_req_reset\n");
#endif
      gcin_reset();
      break;
    case GCIN_req_message:
      {
//        dbg("GCIN_req_message\n");
        message_cb(rx_msg);
      }
      break;
    default:
      if (gcin_clients[fd].type == Connection_type_tcp) {
        dbg_time("Invalid request %x from:", req.req_no);
        struct sockaddr_in addr;
        socklen_t len=sizeof(addr);
        bzero(&addr, sizeof(addr));

        if (!getpeername(fd, (struct sockaddr *)&addr, &len)) {
          dbg("%s\n", inet_ntoa(addr.sin_addr));
        } else {
          perror("getpeername\n");
        }
      } else {
        dbg_time("Invalid request %x from unix client\n", req.req_no);
      }
      shutdown_client(fd);
      break;
  }

  if (gcin_clients[fd].write_failed)
    shutdown_client(fd);
}
