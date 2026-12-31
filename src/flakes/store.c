#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <ctype.h>
#include <errno.h>
#include <dirent.h>
#include <limits.h>
int native_install(const char *,const char *,const char *);
static int name_ok(const char *s){if(!s||!*s||strlen(s)>100||!isalnum((unsigned char)*s))return 0;for(;*s;s++)if(!isalnum((unsigned char)*s)&&*s!='-'&&*s!='_'&&*s!='.')return 0;return 1;}
static int run(char *const args[]){pid_t p=fork();int st;if(p<0)return 1;if(!p){execv(args[0],args);_exit(127);}while(waitpid(p,&st,0)<0){if(errno!=EINTR)return 1;}return !WIFEXITED(st)||WEXITSTATUS(st)!=0;}
static int copy(const char *a,const char *b){char *const args[]={"/bin/cp","-a","--",(char*)a,(char*)b,NULL};return run(args);}
static int join(char *out,const char *a,const char *b){return snprintf(out,PATH_MAX,"%s/%s",a,b)>=PATH_MAX;}
static int publish(const char *gen){if(symlink(gen,".next"))return 1;if(rename(".next","current")){unlink(".next");return 1;}return 0;}
int store_command(int argc,char **argv){
 if(geteuid()==0){fprintf(stderr,"Root execution disabled\n");return 1;}
 const char *cmd=argv[1];char store[PATH_MAX],pkg[PATH_MAX],old[PATH_MAX],gen[]="generation.XXXXXXXX",path[PATH_MAX],dest[PATH_MAX],stage[PATH_MAX];
 if(argc<3)return 1;
 if(!strcmp(cmd,"store-init")){
  if(argc!=3||mkdir(argv[2],0700)||chdir(argv[2])||!mkdtemp(gen)||join(path,gen,"packages")||mkdir(path,0700)||publish(gen))return 1;
  puts("[OK] Private store initialized");return 0;
 }
 if(!realpath(argv[2],store))return 1;
 struct stat sb;if(lstat(store,&sb)||!S_ISDIR(sb.st_mode)||sb.st_uid!=geteuid()||(sb.st_mode&077))return 1;
 if(!strcmp(cmd,"store-install")&&(argc!=6||!realpath(argv[3],pkg)||!name_ok(argv[5])))return 1;
 if(chdir(store))return 1;
 int lock=open("lock",O_CREAT|O_RDWR|O_NOFOLLOW,0600);if(lock<0||flock(lock,LOCK_EX))return 1;
 ssize_t n=readlink("current",old,sizeof old-1);if(n<0)return 1;old[n]=0;if(strncmp(old,"generation.",11)||!name_ok(old))return 1;
 if(join(path,old,"packages"))return 1;
 if(!strcmp(cmd,"store-list")){DIR *d=opendir(path);if(!d)return 1;struct dirent *e;while((e=readdir(d)))if(e->d_name[0]!='.')puts(e->d_name);closedir(d);return 0;}
 if(strcmp(cmd,"store-install")&&strcmp(cmd,"store-remove"))return 1;
 if(!strcmp(cmd,"store-remove")&&(argc!=4||!name_ok(argv[3])))return 1;
 const char *name=!strcmp(cmd,"store-install")?argv[5]:argv[3];
 if(!mkdtemp(gen)||join(dest,gen,"packages")||copy(path,dest)||join(path,dest,name))return 1;
 if(!strcmp(cmd,"store-remove")){if(lstat(path,&sb)||!S_ISDIR(sb.st_mode))return 1;char *const args[]={"/bin/rm","-r","--",path,NULL};if(run(args))return 1;}
 else {
  if(!lstat(path,&sb)||errno!=ENOENT){fprintf(stderr,"Package already installed\n");return 1;}
  /* Extract using RC4 in a child; capture its private staging directory. */
  int fds[2];if(pipe(fds))return 1;pid_t p=fork();if(p<0)return 1;
  if(!p){close(fds[0]);dup2(fds[1],STDOUT_FILENO);close(fds[1]);int r=native_install(pkg,argv[4],name);fflush(stdout);_exit(r);}
  close(fds[1]);FILE *f=fdopen(fds[0],"r");if(!f)return 1;char line[PATH_MAX+100];stage[0]=0;
  while(fgets(line,sizeof line,f)){if(!strncmp(line,"Isolated transaction: ",22)){line[strcspn(line,"\n")]=0;snprintf(stage,sizeof stage,"%.4095s",line+22);}}fclose(f);int st;if(waitpid(p,&st,0)<0||!WIFEXITED(st)||WEXITSTATUS(st)||strncmp(stage,"/tmp/flakes-rc4.",16))return 1;
  char manifest[PATH_MAX];if(join(manifest,stage,"ownership.tsv"))return 1;FILE *incoming=fopen(manifest,"r");if(!incoming)return 1;
  DIR *d=opendir(dest);if(!d)return 1;struct dirent *e;int conflict=0;
  while((e=readdir(d))){if(e->d_name[0]=='.')continue;char existing[PATH_MAX],m[PATH_MAX];if(join(existing,dest,e->d_name)||join(m,existing,"ownership.tsv"))return 1;FILE *db=fopen(m,"r");if(!db)return 1;char a[4096],b[4096];rewind(incoming);while(fgets(a,sizeof a,incoming)){char *x=strchr(a,'\t');if(!x)return 1;x++;x[strcspn(x,"\n")]=0;rewind(db);while(fgets(b,sizeof b,db)){char *y=strchr(b,'\t');if(!y)return 1;y++;y[strcspn(y,"\n")]=0;size_t lx=strlen(x),ly=strlen(y);if(!strcmp(x,y)||(lx<ly&&!strncmp(x,y,lx)&&y[lx]=='/')||(ly<lx&&!strncmp(x,y,ly)&&x[ly]=='/'))conflict=1;}}fclose(db);}
  closedir(d);fclose(incoming);if(conflict){fprintf(stderr,"File ownership conflict\n");return 1;}if(copy(stage,path))return 1;
 }
 if(getenv("FLAKES_TEST_ABORT")){fprintf(stderr,"Injected failure before commit\n");return 1;}
 if(publish(gen))return 1;
 printf("[OK] Committed %s\n",name);return 0;
}
