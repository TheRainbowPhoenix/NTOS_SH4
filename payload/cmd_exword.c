/* Original native landscape CMD.EXE, built from the NTOS API only.
 * Physical QWERTY is primary. A compact, optional symbol assist panel
 * provides punctuation, space, backspace and enter. No WinCE DLL or CRT.
 */
#include <stdint.h>
#include "nt_cmd_model.h"

#define ROWS 20
#define COLS 64
#define RETURN_CHILD 0x434d4401

static const void **host;
static char line[NT_LAUNCH_TEXT], previous[NT_LAUNCH_TEXT];
static unsigned len, panel, count, scroll;
static char history[ROWS][COLS];
static const char *symbols[2] = {"1234567890-_=./\\:+", "()[]{}!?@#$%^*,~"};

static void copy(char *out, unsigned cap, const char *s)
{
    unsigned i = 0;
    while (i + 1 < cap && s[i]) { out[i] = s[i]; ++i; }
    out[i] = 0;
}
static void log_line(const char *s)
{
    if (count == ROWS) {
        for (unsigned i = 1; i < ROWS; ++i)
            copy(history[i-1], COLS, history[i]);
        --count;
    }
    copy(history[count++], COLS, s);
    scroll = 0;
}
static void text(unsigned x, unsigned y, const char *s)
{
    ((void (*)(uint32_t,uint32_t,const char *))host[16])(x,y,s);
}
static void fill(unsigned x, unsigned y, unsigned r, unsigned b, unsigned c)
{
    ((void (*)(uint32_t,uint32_t,uint32_t,uint32_t,uint32_t))host[9])(x,y,r,b,c);
}
static void draw(void)
{
    ((void (*)(uint32_t))host[6])(0xffffu);
    text(8,5,"NTOSH CMD  |  QWERTY / SHIFT / ALPHA  |  EXIT: picker");
    text(8,22,"AUDIO/LAYOUT: symbols   HISTORY: recall   PgUp/PgDn");
    unsigned bottom = panel ? 202u : 300u, visible = (bottom-61u)/16u;
    unsigned end = scroll < count ? count-scroll : 0;
    unsigned start = end > visible ? end-visible : 0;
    for (unsigned i=start;i<end;++i)
        text(8,40u+(i-start)*16u,history[i]);
    fill(5,bottom-19,523,bottom+1,0xe71cu);
    text(8,bottom-17,">");
    text(25,bottom-17,line+(len>61u?len-61u:0u));
    if (panel) {
        for (unsigned row=0;row<2;++row) {
            for (unsigned i=0;symbols[row][i] && i<20u;++i) {
                unsigned x=4u+i*26u,y=208u+row*34u;
                char s[2]={symbols[row][i],0};
                fill(x,y,x+24,y+31,0xe71cu);
                text(x+7,y+7,s);
            }
        }
        fill(4,279,256,316,0xe71cu);text(97,289,"SPACE");
        fill(260,279,340,316,0xe71cu);text(282,289,"DEL");
        fill(344,279,432,316,0xe71cu);text(360,289,"ENTER");
        fill(436,279,524,316,0xe71cu);text(455,289,"HIDE");
    } else {
        fill(431,302,524,319,0xe71cu);text(441,303,"SYMBOLS");
    }
    ((void (*)(void))host[2])();
}
static void input(unsigned ch)
{
    if (ch==8u) {
        if (len)line[--len]=0;
    } else if (ch>=32u && ch<=126u && len+1u<sizeof line) {
        line[len++]=(char)ch;line[len]=0;
    } else if (ch==9u && len+1u<sizeof line) {
        line[len++]=' ';line[len]=0;
    }
    scroll=0;
}
static void directory(void)
{
    char names[256];
    int result=((int (*)(char *,unsigned))host[90])(names,sizeof names);
    if(result<0){log_line("Cannot enumerate content folder");return;}
    unsigned start=0;
    for(unsigned i=0;names[i];++i)if(names[i]=='\n'){
        names[i]=0;log_line(names+start);start=i+1;
    }
    if(result)log_line("More entries: EXIT to the file picker");
}
static int execute(void)
{
    NT_CMD_ACTION a;
    nt_cmd_parse(line,&a);
    copy(previous,sizeof previous,line);
    if(a.kind!=NT_CMD_EMPTY)log_line(line);
    line[0]=0;len=0;
    switch(a.kind) {
    case NT_CMD_EMPTY: break;
    case NT_CMD_HELP:
        log_line("HELP CLS DIR RUN KB EXIT");
        log_line("SH4CC TRY.C -o TRY.OBJ");
        log_line("SHLINK -f exe -o TRY.EXE NTRT.OBJ TRY.OBJ");
        log_line("TRY.EXE  |  ASMSH source.src -object -o file.obj");
        break;
    case NT_CMD_CLS: count=scroll=0;break;
    case NT_CMD_KB: panel=!panel;break;
    case NT_CMD_DIR: directory();break;
    case NT_CMD_EXIT: return 1;
    case NT_CMD_RUN:
        if(nt_cmd_eq(a.path+6,7,"cmd.exe") && !a.path[13]) {
            log_line("Already in CMD");break;
        }
        if(((int (*)(const char *,const char *))host[NT_LAUNCH_ARGS_SLOT])(a.path,a.args))
            return RETURN_CHILD;
        log_line("Cannot launch EXE (flat content folder only)");
        break;
    default: log_line("Unsupported command or syntax; try HELP");break;
    }
    return 0;
}
static unsigned touch(unsigned x,unsigned y)
{
    if(!panel){if(x>=431u && y>=302u)panel=1;return 0;}
    if(y>=279u && y<317u) {
        if(x<256u)return ' ';
        if(x<340u)return 8;
        if(x<432u)return 0x94u;
        panel=0;return 0;
    }
    if(y>=208u && y<276u && x>=4u && x<524u) {
        unsigned row=(y-208u)/34u,i=(x-4u)/26u;
        if((x-4u)%26u>=24u || (y-208u)%34u>=31u)return 0;
        unsigned n=0;while(symbols[row][n])++n;
        if(i<n)return (unsigned char)symbols[row][i];
    }
    return 0;
}
int main(const void **api,char **argv,char **envp)
{
    (void)envp;
    if(!api || !argv)return 1; /* older D01 has no extended slots */
    host=api;
    log_line("NTOS/SH4 command processor. Type HELP.");
    for(;;) {
        draw();
        uint32_t x=0,y=0,d=0;
        unsigned event=((uint32_t (*)(uint32_t *,uint32_t *,uint32_t *))host[15])(&x,&y,&d);
        unsigned ch=event==3u?x:event==1u && d==1u?touch(x,y):0u;
        if(ch==0x80u)return 0;
        if(ch==0xb3u){panel=!panel;continue;}
        if(ch==0x90u){copy(line,sizeof line,previous);len=0;while(line[len])++len;continue;}
        if(ch==0x91u){line[0]=0;len=0;continue;}
        if(ch==0x92u || ch==0x95u){if(scroll+1u<count)++scroll;continue;}
        if(ch==0x93u || ch==0x96u){if(scroll)--scroll;continue;}
        if(ch==0x94u || ch==13u) {
            int result=execute();
            if(result)return result==1?0:result;
        } else input(ch);
    }
}
