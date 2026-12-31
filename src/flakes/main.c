#include <stdio.h>
#include <string.h>
#include <curl/curl.h>
#include "config.h"
#include "repository.h"
int native_install(const char *,const char *,const char *);
int store_command(int, char **);
int resolve_command(int,char **);
#include "upgrade.h"
int main(int argc,char **argv) {
    if(argc>1 && !strcmp(argv[1],"system")) return system_command(argc,argv);
    if(argc>1 && !strcmp(argv[1],"repo-install")) return resolve_command(argc,argv);
    if(argc>1 && !strncmp(argv[1],"store-",6)) return store_command(argc,argv);
    if(argc==5 && !strcmp(argv[1],"install-test")) return native_install(argv[2],argv[3],argv[4]);
    if(argc==1 || !strcmp(argv[1],"--version")){printf("Flakes:%s\nEngine: Native C\n",FLAKES_VERSION);return 0;}
    if(!strcmp(argv[1],"--help")){puts("flake sync (system trust and cache)\nflake sync URL TRUSTED_PUBLIC_KEY OUTPUT\nflake --version\nNative: .frost; AUR: .frost.zst\nflake install-test ARCHIVE SHA256 NAME\nflake system status\nflake system check\nflake system upgrade --dry-run\nSystem modifications disabled.");return 0;}
    if(!strcmp(argv[1],"sync") && argc==2){if(curl_global_init(CURL_GLOBAL_DEFAULT)!=CURLE_OK)return 1;int rc=repo_sync(REPO_INDEX,"/etc/flakes/keys/flakes-public.pem","/var/cache/flakes/index.json");curl_global_cleanup();return rc;}
    if(!strcmp(argv[1],"sync") && argc==5){if(curl_global_init(CURL_GLOBAL_DEFAULT)!=CURLE_OK)return 1;int rc=repo_sync(argv[2],argv[3],argv[4]);curl_global_cleanup();return rc;}
    fprintf(stderr,"Unsupported command or arguments; see --help\n");return 1;
}
