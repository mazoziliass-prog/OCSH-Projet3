#define _POSIX_C_SOURCE 200809L
/*
 * OCSH - mini-shell pedagogique en C.
 * Architecture : REPL -> tokenize -> parse_pipeline -> expand_word ->
 * execute_pipeline. Les commandes internes sont traitees dans le shell
 * lorsque leur effet doit persister (ex. chdir pour go). Les commandes
 * externes sont lancees avec fork/execvp puis synchronisees avec waitpid.
 */
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <termios.h>
#include <sys/wait.h>
#include <unistd.h>

#define MAX_ARGS 128
#define MAX_CMDS 32
#define MAX_ALIASES 32
#define MAX_JOBS 64
#define LINE_SIZE 8192

typedef struct { char *name, *value; } Alias;
typedef struct { int id; pid_t pgid; char command[256]; int state; } Job; /* 0=done, 1=running, 2=stopped */
typedef struct {
    char *argv[MAX_ARGS]; int argc;
    char *infile, *outfile; int append;
} Command;
static Alias aliases[MAX_ALIASES]; static int alias_count;
static Job jobs[MAX_JOBS]; static int job_count, next_job=1;
static int last_status=0; static pid_t last_bg=0;
static char *history_items[512]; static int history_count=0;
static volatile sig_atomic_t child_changed=0;
static int interactive_mode=0;
static pid_t shell_pgid=0;

static void on_sigchld(int sig){ (void)sig; child_changed=1; }
static void on_sigint(int sig){ (void)sig; write(STDOUT_FILENO,"\n",1); }
/* Recolte les processus termines des groupes lances en arriere-plan. */
static void reap_jobs(void){
    int st;
    for(int i=0;i<job_count;i++) if(jobs[i].state==1){
        while(waitpid(-jobs[i].pgid,&st,WNOHANG)>0){}
        if(kill(-jobs[i].pgid,0)<0&&errno==ESRCH)jobs[i].state=0;
    }
    child_changed=0;
}
static char *trim(char *s){ while(isspace((unsigned char)*s))s++; size_t n=strlen(s); while(n&&isspace((unsigned char)s[n-1]))s[--n]=0; return s; }
static char *strdup_safe(const char *s){ char *p=strdup(s?s:""); if(!p){perror("strdup");exit(1);} return p; }
static void set_alias(const char *n,const char *v){
    for(int i=0;i<alias_count;i++) if(!strcmp(aliases[i].name,n)){free(aliases[i].value);aliases[i].value=strdup_safe(v);return;}
    if(alias_count<MAX_ALIASES){aliases[alias_count].name=strdup_safe(n);aliases[alias_count++].value=strdup_safe(v);} else fprintf(stderr,"ocsh: alias table pleine\n");
}
static const char *get_alias(const char *n){for(int i=0;i<alias_count;i++)if(!strcmp(aliases[i].name,n))return aliases[i].value;return NULL;}
static void init_aliases(void){set_alias("list","ls");set_alias("show","cat");set_alias("copy","cp");set_alias("move","mv");set_alias("del","rm");set_alias("newdir","mkdir");set_alias("newfile","touch");}
static char *command_substitute(const char *cmd){
    FILE *f=popen(cmd,"r"); if(!f)return strdup_safe(""); size_t cap=256,n=0; char *out=malloc(cap); if(!out){pclose(f);return strdup_safe("");}
    int c; while((c=fgetc(f))!=EOF){if(n+2>=cap){cap*=2;out=realloc(out,cap);if(!out)break;}out[n++]=(char)c;} if(out){while(n&&out[n-1]=='\n')n--;out[n]=0;} pclose(f); return out?out:strdup_safe("");
}
/* Expand $NAME, ${NAME}, $?, $!, and $(command). */
static char *expand_word(const char *s){
    size_t cap=strlen(s)*4+128,n=0; char *o=calloc(cap,1); if(!o)return NULL;
    for(size_t i=0;s[i];){
        char *v=NULL; size_t used=0;
        if(s[i]=='$' && s[i+1]=='('){size_t j=i+2;int d=1;while(s[j]&&d){if(s[j]=='(')d++;else if(s[j]==')')d--;j++;}if(!d){char *cmd=strndup(s+i+2,j-i-3);v=command_substitute(cmd);free(cmd);used=j-i;}}
        else if(s[i]=='`'){size_t j=i+1;while(s[j]&&s[j]!='`')j++;if(s[j]=='`'){char *cmd=strndup(s+i+1,j-i-1);v=command_substitute(cmd);free(cmd);used=j-i+1;}}
        else if(s[i]=='$' && s[i+1]=='{'){size_t j=i+2;while(s[j]&&s[j]!='}')j++;if(s[j]=='}'){char *k=strndup(s+i+2,j-i-2);v=getenv(k);v=strdup_safe(v?v:"");free(k);used=j-i+1;}}
        else if(s[i]=='$' && s[i+1]=='?'){char b[32];snprintf(b,sizeof b,"%d",last_status);v=strdup_safe(b);used=2;}
        else if(s[i]=='$' && s[i+1]=='!'){char b[32];snprintf(b,sizeof b,"%ld",(long)last_bg);v=strdup_safe(b);used=2;}
        else if(s[i]=='$' && (isalpha((unsigned char)s[i+1])||s[i+1]=='_')){size_t j=i+1;while(isalnum((unsigned char)s[j])||s[j]=='_')j++;char *k=strndup(s+i+1,j-i-1);v=strdup_safe(getenv(k)?getenv(k):"");free(k);used=j-i;}
        if(v){size_t z=strlen(v);while(n+z+1>=cap){cap*=2;o=realloc(o,cap);}memcpy(o+n,v,z);n+=z;free(v);i+=used;}
        else {if(n+2>=cap){cap*=2;o=realloc(o,cap);}o[n++]=s[i++];}
    }o[n]=0;return o;
}
/* Tokenizer: preserves quoted whitespace; recognizes ->, <, >, >>, &, ;. */
/* Analyse lexicale minimale : citations simples/doubles et operateurs du sujet. */
static int tokenize(const char *line,char *tok[],int max){
    int nt=0;size_t i=0,L=strlen(line);
    while(i<L){while(i<L&&isspace((unsigned char)line[i]))i++;if(i>=L)break;if(nt>=max)break;
        if(line[i]=='>'||line[i]=='<'||line[i]=='&'||line[i]==';'){size_t z=1;if(line[i]=='>'&&line[i+1]=='>')z=2;tok[nt++]=strndup(line+i,z);i+=z;continue;}
        if(line[i]=='-'&&line[i+1]=='>'){tok[nt++]=strdup("->");i+=2;continue;}
        char *b=calloc(L-i+1,1);size_t n=0;char q=0;int subdepth=0;
        while(i<L){char c=line[i];if(q){if(c==q){q=0;i++;continue;}if(c=='\\'&&q=='"'&&line[i+1])i++;b[n++]=line[i++];}
            else {if(c=='$'&&line[i+1]=='('){subdepth++;b[n++]=line[i++];b[n++]=line[i++];continue;}if(subdepth>0){if(c=='(')subdepth++;else if(c==')')subdepth--;b[n++]=line[i++];continue;}if(c=='\''||c=='"'){q=c;i++;continue;}if(isspace((unsigned char)c)||c=='>'||c=='<'||c=='&'||c==';'||(c=='-'&&line[i+1]=='>'))break;if(c=='\\'&&line[i+1])i++;b[n++]=line[i++];}}
        b[n]=0;tok[nt++]=b;
    }return nt;
}
static void free_tokens(char *t[],int n){for(int i=0;i<n;i++)free(t[i]);}
/* Construit les commandes d un pipeline et memorise leurs redirections. */
static int parse_pipeline(char *t[],int nt,Command c[],int *nc,int *background){
    *nc=1;*background=0;memset(c,0,sizeof(Command)*MAX_CMDS);
    for(int i=0;i<nt;i++){
        if(!strcmp(t[i],"&")&&i==nt-1){*background=1;continue;}
        if(!strcmp(t[i],"->")){if(*nc>=MAX_CMDS)return -1;(*nc)++;continue;}
        Command *x=&c[*nc-1];
        if(!strcmp(t[i],">")||!strcmp(t[i],">>")||!strcmp(t[i],"<")){if(i+1>=nt)return -1;if(t[i][0]=='<')x->infile=strdup_safe(t[++i]);else{x->outfile=strdup_safe(t[++i]);x->append=(t[i-1][1]=='>');}continue;}
        if(x->argc<MAX_ARGS-1)x->argv[x->argc++]=expand_word(t[i]);
    }
    for(int k=0;k<*nc;k++) c[k].argv[c[k].argc]=NULL;
    return 0;
}
static int builtin(const char *s){const char *b[]={"go","cd","quit","path","say","info","past","osinfo","alias","unalias","export","jobs","fg","bg",NULL};for(int i=0;b[i];i++)if(!strcmp(s,b[i]))return 1;return 0;}
/* Les builtins modifies ici s executent dans le processus parent si possible. */
static int run_builtin(Command *c){
    char **a=c->argv;int n=c->argc;if(!n)return 0;
    if(!strcmp(a[0],"quit")){exit(n>1?atoi(a[1]):0);}
    if(!strcmp(a[0],"go")||!strcmp(a[0],"cd")){const char *p=n>1?a[1]:getenv("HOME");if(!p)p="/";if(chdir(p)<0){fprintf(stderr,"ocsh: %s: ",a[0]);perror(p);return 1;}return 0;}
    if(!strcmp(a[0],"path")){char b[4096];if(getcwd(b,sizeof b))puts(b);return 0;}
    if(!strcmp(a[0],"say")){for(int i=1;i<n;i++)printf("%s%s",a[i],i<n-1?" ":"");putchar('\n');return 0;}
    if(!strcmp(a[0],"info")){puts("Systèmes d’Exploitation -- UIR/ESIN");return 0;}
    if(!strcmp(a[0],"osinfo")){puts("Systèmes d’Exploitation -- UIR/ESIN");return 0;}
    if(!strcmp(a[0],"past")){for(int i=0;i<history_count;i++)printf("%d  %s\n",i+1,history_items[i]);return 0;}
    if(!strcmp(a[0],"alias")){if(n==1){for(int i=0;i<alias_count;i++)printf("alias %s='%s'\n",aliases[i].name,aliases[i].value);return 0;}char *eq=strchr(a[1],'=');if(eq){*eq=0;set_alias(a[1],eq+1);return 0;}const char *v=get_alias(a[1]);if(v)printf("alias %s='%s'\n",a[1],v);else fprintf(stderr,"alias: introuvable\n");return v?0:1;}
    if(!strcmp(a[0],"unalias")){if(n<2)return 1;for(int i=0;i<alias_count;i++)if(!strcmp(aliases[i].name,a[1])){free(aliases[i].name);free(aliases[i].value);aliases[i]=aliases[--alias_count];return 0;}return 1;}
    if(!strcmp(a[0],"export")){if(n<2)return 0;for(int i=1;i<n;i++){char *eq=strchr(a[i],'=');if(eq){*eq=0;setenv(a[i],eq+1,1);}else{const char *v=getenv(a[i]);if(v)setenv(a[i],v,1);}}return 0;}
    if(!strcmp(a[0],"jobs")){for(int i=0;i<job_count;i++)if(jobs[i].state)printf("[%d] %s %s\n",jobs[i].id,jobs[i].state==2?"Stopped":"Running",jobs[i].command);return 0;}
    if(!strcmp(a[0],"fg")||!strcmp(a[0],"bg")){if(!job_count){fprintf(stderr,"%s: aucun job\n",a[0]);return 1;}int ix=job_count-1;if(n>1){int id=atoi(a[1]);for(int i=0;i<job_count;i++)if(jobs[i].id==id)ix=i;}if(!strcmp(a[0],"bg")){if(kill(-jobs[ix].pgid,SIGCONT)<0){perror("bg");return 1;}jobs[ix].state=1;return 0;}if(interactive_mode)tcsetpgrp(STDIN_FILENO,jobs[ix].pgid);if(kill(-jobs[ix].pgid,SIGCONT)<0){perror("fg");if(interactive_mode)tcsetpgrp(STDIN_FILENO,shell_pgid);return 1;}int st=0;while(waitpid(-jobs[ix].pgid,&st,WUNTRACED)>0){if(WIFSTOPPED(st)){jobs[ix].state=2;break;}}if(interactive_mode)tcsetpgrp(STDIN_FILENO,shell_pgid);if(kill(-jobs[ix].pgid,0)<0&&errno==ESRCH)jobs[ix].state=0;return WIFEXITED(st)?WEXITSTATUS(st):0;}
    return 1;
}
/* Applique les redirections apres les raccordements de pipe. */
static void apply_redirs(Command *c){if(c->infile){int fd=open(c->infile,O_RDONLY);if(fd<0){perror(c->infile);_exit(1);}dup2(fd,STDIN_FILENO);close(fd);}if(c->outfile){int flags=O_WRONLY|O_CREAT|(c->append?O_APPEND:O_TRUNC);int fd=open(c->outfile,flags,0644);if(fd<0){perror(c->outfile);_exit(1);}dup2(fd,STDOUT_FILENO);close(fd);}}
/* Lance chaque etape dans son propre fils et les rassemble en groupe de processus. */
static int execute_pipeline(Command c[],int nc,int bg,const char *line){
    if(nc==1&&c[0].argc&&builtin(c[0].argv[0])&&!bg){int savein=dup(0),saveout=dup(1);if(c[0].infile||c[0].outfile){if(c[0].infile){int fd=open(c[0].infile,O_RDONLY);if(fd<0){perror(c[0].infile);return 1;}dup2(fd,0);close(fd);}if(c[0].outfile){int fd=open(c[0].outfile,O_WRONLY|O_CREAT|(c[0].append?O_APPEND:O_TRUNC),0644);if(fd<0){perror(c[0].outfile);return 1;}dup2(fd,1);close(fd);}}int r=run_builtin(&c[0]);fflush(NULL);dup2(savein,0);dup2(saveout,1);close(savein);close(saveout);return r;}
    int pipes[MAX_CMDS-1][2];for(int i=0;i<nc-1;i++)if(pipe(pipes[i])<0){perror("pipe");return 1;}
    pid_t pids[MAX_CMDS],pgid=0;
    for(int i=0;i<nc;i++){
        pid_t p=fork();if(p<0){perror("fork");return 1;}
        if(p==0){if(!pgid)pgid=getpid();setpgid(0,pgid);signal(SIGINT,SIG_DFL);signal(SIGCHLD,SIG_DFL);
            if(i>0) dup2(pipes[i-1][0],0);
            if(i<nc-1) dup2(pipes[i][1],1);
            for(int j=0;j<nc-1;j++){close(pipes[j][0]);close(pipes[j][1]);}
            apply_redirs(&c[i]);if(c[i].argc==0)_exit(0);if(builtin(c[i].argv[0])){int br=run_builtin(&c[i]);fflush(NULL);_exit(br);}execvp(c[i].argv[0],c[i].argv);fprintf(stderr,"ocsh: %s: %s\n",c[i].argv[0],strerror(errno));_exit(errno==ENOENT?127:126);
        }
        if(!pgid) pgid=p;
        setpgid(p,pgid);pids[i]=p;
    }
    for(int i=0;i<nc-1;i++){close(pipes[i][0]);close(pipes[i][1]);}
    if(bg){last_bg=pgid;if(job_count<MAX_JOBS){jobs[job_count].id=next_job++;jobs[job_count].pgid=pgid;jobs[job_count].state=1;snprintf(jobs[job_count].command,sizeof jobs[job_count].command,"%s",line);printf("[%d] %ld\n",jobs[job_count].id,(long)pgid);job_count++;}return 0;}
    if(interactive_mode)tcsetpgrp(STDIN_FILENO,pgid);
    int st=0,stopped=0;for(int i=0;i<nc;i++){pid_t w;do{w=waitpid(pids[i],&st,WUNTRACED);}while(w<0&&errno==EINTR);if(w<0)perror("waitpid");if(w>0&&WIFSTOPPED(st))stopped=1;}
    if(interactive_mode)tcsetpgrp(STDIN_FILENO,shell_pgid);
    if(stopped&&job_count<MAX_JOBS){jobs[job_count].id=next_job++;jobs[job_count].pgid=pgid;jobs[job_count].state=2;snprintf(jobs[job_count].command,sizeof jobs[job_count].command,"%s",line);printf("[%d] Stopped %s\n",jobs[job_count].id,line);job_count++;}
    return WIFEXITED(st)?WEXITSTATUS(st):128+(WIFSIGNALED(st)?WTERMSIG(st):0);
}
/* Point d entree commun aux commandes interactives et aux lignes de script. */
static int run_line(char *line){
    line=trim(line);if(!*line)return 0;char *t[256];int nt=tokenize(line,t,256);if(!nt)return 0;
    /* Expand a leading alias while retaining trailing arguments. */
    const char *av=get_alias(t[0]);if(av){char *old[256];int nn=tokenize(av,old,256);char *merged[256];int m=0;for(int i=0;i<nn&&m<250;i++)merged[m++]=strdup_safe(old[i]);for(int i=1;i<nt&&m<255;i++)merged[m++]=strdup_safe(t[i]);free_tokens(t,nt);free_tokens(old,nn);for(int i=0;i<m;i++)t[i]=merged[i];nt=m;}
    Command c[MAX_CMDS];int nc,bg;if(parse_pipeline(t,nt,c,&nc,&bg)<0){fprintf(stderr,"ocsh: syntaxe invalide\n");free_tokens(t,nt);return 2;}int r=execute_pipeline(c,nc,bg,line);for(int i=0;i<nc;i++){for(int j=0;j<c[i].argc;j++)free(c[i].argv[j]);free(c[i].infile);free(c[i].outfile);}free_tokens(t,nt);last_status=r;return r;
}
/* Small, deliberately documented script language: if/then/else/fi,
 * for NAME in WORDS/do/done, and while CONDITION/do/done. */
static int starts_word(const char *s,const char *w){size_t n=strlen(w);return !strncmp(s,w,n)&&(s[n]==0||isspace((unsigned char)s[n])||s[n]==';');}
static int find_block_end(char **lines,int from,int end,const char *open1,const char *open2,const char *close,const char *middle,int *mid){
    int depth=0; if(mid)*mid=-1;
    for(int i=from;i<end;i++){char *s=trim(lines[i]);
        if(starts_word(s,open1)||(open2&&starts_word(s,open2)))depth++;
        else if(starts_word(s,close)){if(depth==0)return i;depth--;}
        else if(middle&&depth==0&&starts_word(s,middle)&&mid&&*mid<0)*mid=i;
    }return end;
}
static int exec_script_block(char **lines,int begin,int end,int depth){
    if(depth>16){fprintf(stderr,"ocsh: imbrication de script trop profonde\n");return 2;}
    int result=0;
    for(int i=begin;i<end;i++){
        char *s=trim(lines[i]); if(!*s||*s=='#'||!strcmp(s,"then")||!strcmp(s,"do")||!strcmp(s,"else")||!strcmp(s,"fi")||!strcmp(s,"done"))continue;
        if(starts_word(s,"if")){
            char cond[LINE_SIZE];snprintf(cond,sizeof cond,"%s",trim(s+2));char *semi=strstr(cond,"; then");if(semi)*semi=0;
            int mid=-1,fin=find_block_end(lines,i+1,end,"if",NULL,"fi","else",&mid);
            if(fin==end){fprintf(stderr,"ocsh: if sans fi (ligne %d)\n",i+1);return 2;}
            result=run_line(cond);
            if(result==0)result=exec_script_block(lines,i+1,mid>=0?mid:fin,depth+1);
            else if(mid>=0)result=exec_script_block(lines,mid+1,fin,depth+1);
            i=fin;continue;
        }
        if(starts_word(s,"for")){
            char var[128]={0},rest[LINE_SIZE]={0};
            if(sscanf(s,"for %127s in %8191[^\n]",var,rest)<1||!var[0]){fprintf(stderr,"ocsh: syntaxe for invalide\n");return 2;}
            char *semi=strstr(rest,"; do");if(semi)*semi=0;
            int fin=find_block_end(lines,i+1,end,"for",NULL,"done",NULL,NULL);
            if(fin==end){fprintf(stderr,"ocsh: for sans done\n");return 2;}
            char *words[256];int nw=tokenize(rest,words,256);
            for(int k=0;k<nw;k++){char *v=expand_word(words[k]);setenv(var,v?v:"",1);free(v);result=exec_script_block(lines,i+1,fin,depth+1);}
            free_tokens(words,nw);i=fin;continue;
        }
        if(starts_word(s,"while")){
            char cond[LINE_SIZE];snprintf(cond,sizeof cond,"%s",trim(s+5));char *semi=strstr(cond,"; do");if(semi)*semi=0;
            int fin=find_block_end(lines,i+1,end,"while",NULL,"done",NULL,NULL);
            if(fin==end){fprintf(stderr,"ocsh: while sans done\n");return 2;}
            int count=0;while(run_line(cond)==0){if(++count>10000){fprintf(stderr,"ocsh: limite de 10000 iterations atteinte\n");result=2;break;}result=exec_script_block(lines,i+1,fin,depth+1);}
            i=fin;continue;
        }
        result=run_line(s);
    }
    return result;
}
/* Editeur interactif minimal : lecture caractere par caractere et completion Tab. */
static void complete_filename(char *buf,size_t *len,size_t cap){
    size_t start=*len;while(start>0&&!isspace((unsigned char)buf[start-1])&&buf[start-1]!='>'&&buf[start-1]!='<')start--;
    const char *prefix=buf+start;size_t plen=*len-start;DIR *d=opendir(".");if(!d)return;
    char *match=NULL;int count=0;struct dirent *e;
    while((e=readdir(d))){if(!strncmp(e->d_name,prefix,plen)){count++;if(count==1)match=strdup_safe(e->d_name);}}
    closedir(d);
    if(count==1&&match){size_t m=strlen(match);if(m>=plen&&*len+(m-plen)+2<cap){memcpy(buf+*len,match+plen,m-plen);*len+=m-plen;struct stat st;if(stat(match,&st)==0&&S_ISDIR(st.st_mode))buf[(*len)++]='/';buf[*len]=0;write(STDOUT_FILENO,match+plen,m-plen);if(buf[*len-1]=='/')write(STDOUT_FILENO,"/",1);}}
    else if(count>1){write(STDOUT_FILENO,"\n",1);d=opendir(".");if(d){while((e=readdir(d)))if(!strncmp(e->d_name,prefix,plen)){write(STDOUT_FILENO,e->d_name,strlen(e->d_name));write(STDOUT_FILENO,"  ",2);}closedir(d);}write(STDOUT_FILENO,"\n",1);write(STDOUT_FILENO,buf,*len);}
    free(match);
}
static ssize_t read_command_line(char **line,size_t *cap){
    if(!isatty(STDIN_FILENO))return getline(line,cap,stdin);
    struct termios oldt,newt;if(tcgetattr(STDIN_FILENO,&oldt)<0)return getline(line,cap,stdin);
    newt=oldt;newt.c_lflag&=(tcflag_t)~(ICANON|ECHO);newt.c_cc[VMIN]=1;newt.c_cc[VTIME]=0;
    if(tcsetattr(STDIN_FILENO,TCSANOW,&newt)<0)return getline(line,cap,stdin);
    size_t n=0;if(!*line||!*cap){*cap=LINE_SIZE;*line=malloc(*cap);if(!*line){tcsetattr(STDIN_FILENO,TCSANOW,&oldt);return -1;}}
    unsigned char ch;int c;while(read(STDIN_FILENO,&ch,1)==1){c=ch;if(c=='\n'||c=='\r'){write(STDOUT_FILENO,"\n",1);break;}
        if(c==4&&n==0){n=(size_t)-1;break;}
        if(c==3){write(STDOUT_FILENO,"^C\n",3);n=0;break;}
        if(c==127||c==8){if(n){n--;write(STDOUT_FILENO,"\b \b",3);}continue;}
        if(c=='\t'){(*line)[n]=0;complete_filename(*line,&n,*cap);continue;}
        if(isprint((unsigned char)c)){if(n+2>=*cap){size_t nc=*cap*2;char *tmp=realloc(*line,nc);if(!tmp)break;*line=tmp;*cap=nc;}(*line)[n++]=(char)c;write(STDOUT_FILENO,&c,1);}
    }
    tcsetattr(STDIN_FILENO,TCSANOW,&oldt);if(n==(size_t)-1)return -1;(*line)[n]=0;return (ssize_t)n;
}
static int run_script(const char *file){
    FILE *f=fopen(file,"r");if(!f){perror(file);return 1;}
    char **lines=NULL,*line=NULL;size_t cap=0;int n=0,alloc=0;ssize_t got;
    while((got=getline(&line,&cap,f))>=0){(void)got;if(n==alloc){alloc=alloc?alloc*2:32;char **tmp=realloc(lines,(size_t)alloc*sizeof *lines);if(!tmp){perror("realloc");free(line);fclose(f);return 1;}lines=tmp;}lines[n++]=strdup_safe(line);}
    free(line);fclose(f);int r=exec_script_block(lines,0,n,0);for(int i=0;i<n;i++)free(lines[i]);free(lines);return r;
}
int main(int argc,char **argv){
    init_aliases();
    interactive_mode=isatty(STDIN_FILENO);
    if(interactive_mode){shell_pgid=getpid();(void)setpgid(0,0);shell_pgid=getpgrp();signal(SIGTTOU,SIG_IGN);signal(SIGTTIN,SIG_IGN);(void)tcsetpgrp(STDIN_FILENO,shell_pgid);}
    struct sigaction sa={0};sa.sa_handler=on_sigchld;sigemptyset(&sa.sa_mask);sa.sa_flags=SA_RESTART|SA_NOCLDSTOP;sigaction(SIGCHLD,&sa,NULL);
    struct sigaction si={0};si.sa_handler=on_sigint;sigemptyset(&si.sa_mask);si.sa_flags=SA_RESTART;sigaction(SIGINT,&si,NULL);
    if(argc>1)return run_script(argv[1]);
    char *line=NULL; size_t cap=0;
    while(1){if(child_changed)reap_jobs();char cwd[512];if(!getcwd(cwd,sizeof cwd))strcpy(cwd,"?");printf("ocsh:%s> ",cwd);fflush(stdout);ssize_t got=read_command_line(&line,&cap);if(got<0){putchar('\n');break;}if(got>1){line[strcspn(line,"\n")]=0;if(history_count<512)history_items[history_count++]=strdup_safe(line);run_line(line);}}
    free(line);return 0;
}
