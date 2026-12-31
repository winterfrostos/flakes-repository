#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <curl/curl.h>
#include <json-c/json.h>
#include "repository.h"
#include "upgrade.h"
#define RELEASE_URL "https://raw.githubusercontent.com/winterfrostos/flakes-repository/main/releases/27.01/release.json"
static int field(const char *key,char *out,size_t cap) {
    FILE *f=fopen("/etc/os-release","r"); if(!f)return 1;
    char *line=NULL; size_t n=0; int rc=1; size_t k=strlen(key);
    while(getline(&line,&n,f)>=0){
        if(strncmp(line,key,k)||line[k]!='=')continue;
        char *p=line+k+1; p[strcspn(p,"\r\n")]=0;
        size_t len=strlen(p);
        if(len>=2 && p[0]=='"' && p[len-1]=='"'){p[len-1]=0;p++;}
        if(strlen(p)<cap){strcpy(out,p);rc=0;} break;
    }
    free(line);fclose(f);return rc;
}
static const char *strfield(struct json_object *o,const char *k){
    struct json_object *v=NULL;
    return json_object_object_get_ex(o,k,&v)&&json_object_is_type(v,json_type_string)?json_object_get_string(v):NULL;
}
int system_command(int argc,char **argv){
    if(argc<3){fprintf(stderr,"Use system status, check, or upgrade --dry-run\n");return 1;}
    int status=argc==3&&!strcmp(argv[2],"status");
    int check=argc==3&&!strcmp(argv[2],"check");
    int plan=argc==4&&!strcmp(argv[2],"upgrade")&&!strcmp(argv[3],"--dry-run");
    if(!status&&!check&&!plan){fprintf(stderr,"System changes disabled in this build\n");return 1;}
    char id[128],version[128],build[128];
    if(field("ID",id,sizeof id)||strcmp(id,"winterfrost")){fprintf(stderr,"Not a Winter Frost OS installation\n");return 1;}
    if(field("VERSION_ID",version,sizeof version)){fprintf(stderr,"Missing VERSION_ID\n");return 1;}
    int unknown=field("BUILD_ID",build,sizeof build);
    printf("Installed release: %s\nBuild: %s\n",version,unknown?"unknown":build);
    if(status)return 0;
    if(unknown){fprintf(stderr,"BUILD_ID missing; cannot safely identify migration source\n");return 1;}
    char tmp[]="/tmp/flakes-release.XXXXXX";
    if(!mkdtemp(tmp)){perror("mkdtemp");return 1;}
    char path[256];snprintf(path,sizeof path,"%s/release.json",tmp);
    int rc=1;
    if(curl_global_init(CURL_GLOBAL_DEFAULT)==CURLE_OK){
        if(!repo_sync(RELEASE_URL,"/etc/flakes/keys/flakes-public.pem",path)){
            struct json_object *o=json_object_from_file(path);
            if(o){
                const char *release=strfield(o,"release"),*from=strfield(o,"from_build"),*to=strfield(o,"to_build");
                if(!release||!from||!to||strcmp(release,version)){fprintf(stderr,"Invalid or incompatible release metadata\n");}
                else if(!strcmp(build,to)){puts("Already at target build");rc=0;}
                else if(strcmp(build,from)){fprintf(stderr,"No matching migration\n");}
                else {printf("Signed migration available: %s -> %s\n",from,to);puts("Planning only: no package or system files changed");rc=0;}
                json_object_put(o);
            }else fprintf(stderr,"Invalid release JSON\n");
        }
        curl_global_cleanup();
    }
    unlink(path);rmdir(tmp);return rc;
}
