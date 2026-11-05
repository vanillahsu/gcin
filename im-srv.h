typedef enum {
  Connection_type_unix = 1,
  Connection_type_tcp = 2
} Connection_type;

#define GCIN_MAX_MESSAGE (512)

typedef struct {
  ClientState *cs;
  int tag;
  u_int seed;
  Connection_type type;
#if	UNIX
  GIOChannel *channel;
  int fd;
  // the request being received: GCIN_req, then the length and text of a message
  u_char rx[sizeof(GCIN_req) + sizeof(short) + GCIN_MAX_MESSAGE];
  int rx_n;
  gboolean rx_decrypted;
  gboolean write_failed;
#else
#if SHARED_MEMORY
  GCIN_SHM fd;
  DWORD pid;
#else
  HANDLE fd;
#endif
#endif
} GCIN_ENT;

extern GCIN_ENT *gcin_clients;
extern int gcin_clientsN;
extern Server_IP_port srv_ip_port;
