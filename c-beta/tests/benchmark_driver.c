/* SPDX-License-Identifier: Apache-2.0 */
/* Test-only framed transport for the public native chat API. */
#include "対話.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv){
 if(argc!=3)return 2;
 MdChatConfig cfg={argv[1],argv[2],NULL,false,NULL,MD_WEB_AUTO};
 MdChat *c=md_chat_open(&cfg);if(!c)return 2;
 char header[64];
 while(fgets(header,sizeof(header),stdin)){
  char *end=NULL;unsigned long n=strtoul(header,&end,10);
  if(end==header||(*end!='\n'&&*end!='\r')||n>16ul*1024ul*1024ul){md_chat_close(c);return 3;}
  char *input=malloc((size_t)n+1);if(!input){md_chat_close(c);return 4;}
  if(fread(input,1,n,stdin)!=n){free(input);md_chat_close(c);return 3;}
  input[n]=0;
  MdChatReply reply={0};
  bool ok=!memchr(input,0,n)&&md_chat_turn(c,input,&reply);
  free(input);size_t bytes=ok&&reply.text?strlen(reply.text):0;
  printf("%d %d %zu %zu %zu\n",(int)ok,(int)(ok&&reply.resolved),reply.decision_actions,reply.web_searches,bytes);
  if(bytes&&fwrite(reply.text,1,bytes,stdout)!=bytes){md_chat_reply_free(&reply);md_chat_close(c);return 4;}
  fflush(stdout);md_chat_reply_free(&reply);
 }
 md_chat_close(c);return 0;
}
