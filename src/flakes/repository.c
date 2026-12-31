#define _POSIX_C_SOURCE 200809L
#include "repository.h"
#include <curl/curl.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stdint.h>
#define LIMIT (16u * 1024u * 1024u)
struct buffer { unsigned char *p; size_t n; };
static size_t receive(char *p,size_t s,size_t n,void *arg) {
    struct buffer *b=arg;
    if(s && n>SIZE_MAX/s) return 0;
    size_t len=s*n;
    if(len>LIMIT-b->n) return 0;
    unsigned char *next=realloc(b->p,b->n+len+1);
    if(!next) return 0;
    b->p=next; memcpy(b->p+b->n,p,len); b->n+=len; b->p[b->n]=0;
    return len;
}
static int fetch(const char *url,struct buffer *b) {
    CURL *c=curl_easy_init(); if(!c) return -1;
    curl_easy_setopt(c,CURLOPT_URL,url);
    curl_easy_setopt(c,CURLOPT_PROTOCOLS_STR,"https");
    curl_easy_setopt(c,CURLOPT_REDIR_PROTOCOLS_STR,"https");
    curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,1L);
    curl_easy_setopt(c,CURLOPT_MAXREDIRS,5L);
    curl_easy_setopt(c,CURLOPT_FAILONERROR,1L);
    curl_easy_setopt(c,CURLOPT_TIMEOUT,60L);
    curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,receive);
    curl_easy_setopt(c,CURLOPT_WRITEDATA,b);
    CURLcode rc=curl_easy_perform(c);
    if(rc!=CURLE_OK) fprintf(stderr,"Download: %s\n",curl_easy_strerror(rc));
    curl_easy_cleanup(c); return rc==CURLE_OK?0:-1;
}
int repo_sync(const char *url,const char *key,const char *output) {
    struct buffer data={0},sig={0}; int rc=1;
    EVP_PKEY *pk=NULL; EVP_MD_CTX *ctx=NULL;
    char *sigurl=NULL,*tmp=NULL; FILE *f=NULL;
    if(strncmp(url,"https://",8)!=0 || strlen(url)>4096) goto end;
    sigurl=malloc(strlen(url)+5); if(!sigurl) goto end;
    sprintf(sigurl,"%s.sig",url);
    f=fopen(key,"r"); if(!f) {perror(key);goto end;}
    pk=PEM_read_PUBKEY(f,NULL,NULL,NULL); fclose(f); f=NULL;
    if(!pk || EVP_PKEY_id(pk)!=EVP_PKEY_ED25519) {fprintf(stderr,"Expected trusted Ed25519 public key\n");goto end;}
    if(fetch(url,&data)||fetch(sigurl,&sig)||!data.n||sig.n!=64) goto end;
    ctx=EVP_MD_CTX_new();
    if(!ctx || EVP_DigestVerifyInit(ctx,NULL,NULL,NULL,pk)!=1 || EVP_DigestVerify(ctx,sig.p,sig.n,data.p,data.n)!=1) {fprintf(stderr,"Signature verification failed\n");goto end;}
    tmp=malloc(strlen(output)+12); if(!tmp) goto end;
    sprintf(tmp,"%s.XXXXXX",output);
    int fd=mkstemp(tmp); if(fd<0){perror(output);goto end;}
    f=fdopen(fd,"wb"); if(!f){close(fd);unlink(tmp);goto end;}
    int ok=fwrite(data.p,1,data.n,f)==data.n;
    if(fflush(f)!=0 || fsync(fd)!=0) ok=0;
    if(fclose(f)!=0) ok=0;
    f=NULL;
    if(!ok || rename(tmp,output)!=0){unlink(tmp);goto end;}
    printf("[OK] Signed metadata saved: %s\n",output);rc=0;
end:
    if(f) fclose(f);
    EVP_MD_CTX_free(ctx); EVP_PKEY_free(pk);
    free(data.p);free(sig.p);free(sigurl);free(tmp);
    return rc;
}
