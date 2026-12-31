#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#include <archive.h>
#include <archive_entry.h>
#include <openssl/evp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <ctype.h>
#include <errno.h>
static int valid(const char *s){
 if(!s || !*s || strlen(s)>200 || !isalnum((unsigned char)*s)) return 0;
 for(;*s;s++) if(!isalnum((unsigned char)*s)&&*s!='-'&&*s!='_'&&*s!='.') return 0;
 return 1;
}
static int path_ok(const char *s){
 if(!s || strlen(s)>2048) return 0;
 char *p=strdup(s), *q=p, *part; int ok=1;
 if(!p)return 0;
 while((part=strsep(&q,"/"))) if(!valid(part)){ok=0;break;}
 free(p);return ok;
}
int native_install(const char *pkg,const char *hash,const char *name){
 if(geteuid()==0 || !valid(name) || strlen(hash)!=64 || strlen(pkg)<6 || strcmp(pkg+strlen(pkg)-6,".frost")) return 1;
 FILE *f=fopen(pkg,"rb"); if(!f){perror(pkg);return 1;}
 FILE *copy=tmpfile(); EVP_MD_CTX *ctx=EVP_MD_CTX_new(); unsigned char buf[65536],digest[32]; unsigned int len=0; size_t n,total=0; int rc=1;
 if(!copy||!ctx||EVP_DigestInit_ex(ctx,EVP_sha256(),NULL)!=1)goto end;
 while((n=fread(buf,1,sizeof buf,f))){total+=n;if(total>128*1024*1024 || fwrite(buf,1,n,copy)!=n || EVP_DigestUpdate(ctx,buf,n)!=1)goto end;}
 if(ferror(f)||EVP_DigestFinal_ex(ctx,digest,&len)!=1||len!=32||fflush(copy))goto end;
 char hex[65];for(unsigned i=0;i<32;i++)sprintf(hex+2*i,"%02x",digest[i]);
 if(strcmp(hex,hash)){fprintf(stderr,"SHA256 mismatch\n");goto end;}
 rewind(copy);
 char stage[]="/tmp/flakes-rc4.XXXXXXXX";if(!mkdtemp(stage))goto end;
 printf("Isolated transaction: %s\n",stage);
 if(chdir(stage)||mkdir("root",0700))goto end;
 FILE *db=fopen("ownership.tsv","wx");if(!db)goto end;
 struct archive *a=archive_read_new(); struct archive_entry *e; int status=ARCHIVE_FATAL; unsigned count=0; long long bytes=0;
 if(!a)goto dbend;
 archive_read_support_filter_none(a);archive_read_support_format_tar(a);
 if(archive_read_open_fd(a,fileno(copy),65536)!=ARCHIVE_OK)goto archiveend;
 if(chdir("root"))goto archiveend;
 while((status=archive_read_next_header(a,&e))==ARCHIVE_OK){
 const char *p=archive_entry_pathname(e);long long size=archive_entry_size(e);
 if(++count>10000||!path_ok(p)||archive_entry_filetype(e)!=AE_IFREG||archive_entry_symlink(e)||archive_entry_hardlink(e)||size<0||size>128*1024*1024||bytes+size>128*1024*1024){status=ARCHIVE_FATAL;break;}
 bytes+=size;
 char *dirs=strdup(p);if(!dirs){status=ARCHIVE_FATAL;break;}
 int bad=0;for(char *s=dirs;*s;s++)if(*s=='/'){*s=0;if(mkdir(dirs,0700)&&errno!=EEXIST)bad=1;*s='/';}free(dirs);
 if(bad){status=ARCHIVE_FATAL;break;}
 int fd=open(p,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);if(fd<0){status=ARCHIVE_FATAL;break;}
 int result=archive_read_data_into_fd(a,fd);int closed=close(fd);
 if(result!=ARCHIVE_OK||closed||fprintf(db,"%s\t%s\n",name,p)<0){status=ARCHIVE_FATAL;break;}
 }
 if(status==ARCHIVE_EOF&&count&&fflush(db)==0&&fsync(fileno(db))==0){
 if(chdir("..") == 0){FILE *mark=fopen("COMMITTED","wx");if(mark&&fclose(mark)==0){printf("[OK] %u files staged in %s/root\n",count,stage);rc=0;}}
 }
archiveend: archive_read_free(a);
dbend: fclose(db);if(rc)fprintf(stderr,"Rejected archive; incomplete transaction retained at %s\n",stage);
end: if(copy)fclose(copy);fclose(f);EVP_MD_CTX_free(ctx);return rc;
}
