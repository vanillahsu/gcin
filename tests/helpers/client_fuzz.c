/* Runs every client call against a server that test_client makes hostile. */
#define UNIX 1
#include <X11/Xlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include "gcin-im-client.h"
int main(int c,char**v){ GCIN_client_handle*h=gcin_im_client_open(NULL); int n=atoi(v[1]),i;
 for(i=0;i<n;i++){ char*r=NULL; int ret; 
  gcin_im_client_focus_in(h);
  gcin_im_client_forward_key_press(h,'a'+i%26,0,&r); if(r){ strlen(r); free(r);} r=NULL;
  gcin_im_client_forward_key_release(h,'a'+i%26,0,&r); if(r){ strlen(r); free(r);} r=NULL;
  { char*s=NULL; GCIN_PREEDIT_ATTR a[GCIN_PREEDIT_ATTR_MAX_N]; int cur=0,sub=0; int an=gcin_im_client_get_preedit(h,&s,a,&cur,&sub); if(an>GCIN_PREEDIT_ATTR_MAX_N) {printf("ATTN %d\n",an);abort();} if(s){strlen(s);free(s);} }
  gcin_im_client_set_flags(h,1,&ret);
  gcin_im_client_focus_out2(h,&r); if(r){strlen(r);free(r);} r=NULL;
 } puts("finished"); return 0; }
