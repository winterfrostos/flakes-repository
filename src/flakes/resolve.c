#define _GNU_SOURCE
#include <json-c/json.h>
#include <curl/curl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <stdint.h>
#include <ctype.h>
#include <limits.h>
#include "repository.h"
#include "config.h"
int store_command(int,char **);
#define MAX 256
#define BASE "https://raw.githubusercontent.com/winterfrostos/flakes-repository/main/"
static json_object *pkgs[MAX];
static int state[MAX], order[MAX], count, used;
static const char *field(json_object *o,const char *k){json_object *v;return json_object_object_get_ex(o,k,&v)&&json_object_is_type(v,json_type_string)?json_object_get_string(v):NULL;}
static int token(const char *s){if(!s||!*s||strlen(s)>100||!isalnum((unsigned char)*s))return 0;for(;*s;s++)if(!isalnum((unsigned char)*s)&&*s!='-'&&*s!='_'&&*s!='.')return 0;return 1;}
static int lookup(const char *s){if(!s)return -1;for(int i=0;i<count;i++)if(!strcmp(s,field(pkgs[i],"name")))return i;return -1;}
static int visit(int i){if(i<0||state[i]==1)return 1;if(state[i]==2)return 0;state[i]=1;json_object *d;if(!json_object_object_get_ex(pkgs[i],"depends",&d)||!json_object_is_type(d,json_type_array))return 1;for(size_t j=0;j<json_object_array_length(d);j++){json_object *v=json_object_array_get_idx(d,j);if(!json_object_is_type(v,json_type_string)||visit(lookup(json_object_get_string(v))))return 1;}state[i]=2;order[used++]=i;return 0;}
struct sink {FILE *f;size_t n;};
static size_t write_data(char *p,size_t s,size_t n,void *arg){struct sink *b=arg;if(s&&n>SIZE_MAX/s)return 0;size_t z=s*n;if(z>128u*1024u*1024u-b->n)return 0;b->n+=z;return fwrite(p,1,z,b->f);}
static int download(const char *url,const char *path){CURL *c=curl_easy_init();if(!c)return 1;FILE *f=fopen(path,"wb");if(!f){curl_easy_cleanup(c);return 1;}struct sink b={f,0};curl_easy_setopt(c,CURLOPT_URL,url);curl_easy_setopt(c,CURLOPT_PROTOCOLS_STR,"https");curl_easy_setopt(c,CURLOPT_FAILONERROR,1L);curl_easy_setopt(c,CURLOPT_TIMEOUT,120L);curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,write_data);curl_easy_setopt(c,CURLOPT_WRITEDATA,&b);int r=curl_easy_perform(c)!=CURLE_OK;curl_easy_cleanup(c);if(fclose(f))r=1;return r;}
int resolve_command(int argc,char **argv){
 if(geteuid()==0||argc!=5){fprintf(stderr,"Usage: flake repo-install STORE TRUSTED_KEY NAME (non-root)\n");return 1;}
 char tmp[]="/tmp/flakes-rc6.XXXXXXXX",index[PATH_MAX],store[PATH_MAX];if(!realpath(argv[2],store)||!mkdtemp(tmp))return 1;
 snprintf(index,sizeof index,"%s/index.json",tmp);if(curl_global_init(CURL_GLOBAL_DEFAULT)!=CURLE_OK)return 1;
 if(repo_sync(REPO_INDEX,argv[3],index))return 1;
 json_object *root=json_object_from_file(index),*arr,*schema;if(!root||!json_object_object_get_ex(root,"schema",&schema)||!json_object_is_type(schema,json_type_int)||json_object_get_int(schema)!=1||!field(root,"release")||strcmp(field(root,"release"),"27.01")||!json_object_object_get_ex(root,"packages",&arr)||!json_object_is_type(arr,json_type_array)||json_object_array_length(arr)>MAX)return 1;
 count=(int)json_object_array_length(arr);
 for(int i=0;i<count;i++){pkgs[i]=json_object_array_get_idx(arr,i);const char *name=field(pkgs[i],"name"),*ver=field(pkgs[i],"version"),*hash=field(pkgs[i],"sha256");if(!token(name)||!token(ver)||!hash||strlen(hash)!=64||strspn(hash,"0123456789abcdef")!=64)return 1;for(int j=0;j<i;j++)if(!strcmp(name,field(pkgs[j],"name")))return 1;}
 if(visit(lookup(argv[4]))){fprintf(stderr,"Unknown package, missing dependency or dependency cycle\n");return 1;}
 for(int j=0;j<used;j++){json_object *p=pkgs[order[j]];printf("Plan: %s %s\n",field(p,"name"),field(p,"version"));}
 fflush(stdout);
 for(int j=0;j<used;j++){json_object *p=pkgs[order[j]];const char *name=field(p,"name"),*ver=field(p,"version");char url[1024],path[PATH_MAX];snprintf(url,sizeof url,BASE "core/%s-%s.frost",name,ver);snprintf(path,sizeof path,"%s/%d.frost",tmp,j);if(download(url,path))return 1;char *args[]={argv[0],"store-install",store,path,(char*)field(p,"sha256"),(char*)name,NULL};pid_t pid=fork();if(pid<0)return 1;if(!pid){int r=store_command(6,args);fflush(stdout);_exit(r);}int status;if(waitpid(pid,&status,0)<0||!WIFEXITED(status)||WEXITSTATUS(status))return 1;unlink(path);}
 json_object_put(root);unlink(index);rmdir(tmp);curl_global_cleanup();return 0;
}
