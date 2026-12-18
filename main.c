#include "ai.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* 把棋盘逐行打印出来，X 是黑棋，O 是白棋。 */
static void board(const Game *g) {
    puts("   A B C D E F G H I J K L M N O");
    for(int y=0;y<SIZE;y++) {
        printf("%2d ",SIZE-y);
        for(int x=0;x<SIZE;x++) {
            Stone s=g->board.cell[y][x];
            printf("%c%s",s==BLACK?'X':s==WHITE?'O':'.',x==SIZE-1?"":" ");
        }
        printf(" %d\n",SIZE-y);
    }
}
/* 把 H8 这样的坐标转成棋盘数组的位置。 */
static int parse(char *s) {
    if(!s[0] || !s[1]) return -1;
    int x=toupper((unsigned char)s[0])-'A';
    char *end;
    long y=strtol(s+1,&end,10);
    while(*end && isspace((unsigned char)*end)) end++;
    if(*end || x<0 || x>=SIZE || y<1 || y>SIZE) return -1;
    return (SIZE-(int)y)*SIZE+x;
}
/* 菜单选模式，然后轮流读取坐标或调用 AI。 */
int main(int argc,char **argv) {
    Stone ai=EMPTY;
    int sims=128;
    const char *path="model.bin";
    if(argc==1) {
        char choice[32];
        puts("1. Human BLACK, AI WHITE");
        puts("2. Human WHITE, AI BLACK");
        puts("3. Two players");
        printf("Choose 1, 2 or 3: ");
        fflush(stdout);
        if(!fgets(choice,sizeof choice,stdin)) return 1;
        if(choice[0]=='1') ai=WHITE;
        else if(choice[0]=='2') ai=BLACK;
        else if(choice[0]=='3') ai=EMPTY;
        else {fputs("Invalid selection\n",stderr);return 2;}
    }
    for(int i=1;i<argc;i++) {
        if(!strcmp(argv[i],"--ai") && i+1<argc) {
            const char *s=argv[++i];
            if(!strcmp(s,"black")) ai=BLACK;
            else if(!strcmp(s,"white")) ai=WHITE;
            else if(!strcmp(s,"none")) ai=EMPTY;
            else {fprintf(stderr,"Invalid --ai\n");return 2;}
        } else if(!strcmp(argv[i],"--sims") && i+1<argc) {
            char *end;
            long n=strtol(argv[++i],&end,10);
            if(*end || n<0 || n>MAX_SIMS) {fprintf(stderr,"Invalid --sims\n");return 2;}
            sims=(int)n;
        } else if(!strcmp(argv[i],"--model") && i+1<argc) path=argv[++i];
        else {fprintf(stderr,"Usage: %s [--ai black|white|none] [--sims 0..4096] [--model path]\n",argv[0]);return 2;}
    }
    static Model model;
    if(ai && !model_load(&model,path)) {fprintf(stderr,"Cannot load model: %s\n",path);return 1;}
    Game g={0};
    char line[80];
    for(;;) {
        board(&g);
        if(g.result!=PLAYING) {
            const char *result=g.result==BLACK_WIN?"BLACK wins":g.result==DRAW?"Draw":
                g.result==WHITE_WIN?"WHITE wins":g.result==OVERLINE?"BLACK overline: WHITE wins":
                g.result==DOUBLE_FOUR?"BLACK double-four: WHITE wins":"BLACK double-three: WHITE wins";
            printf("%s  U undo, R restart, Q quit\n",result);
        }
        if(g.result==PLAYING && ai && next_player(&g)==ai) {
            Point p=ai_move(&g,&model,sims);
            if(play(&g,p)!=OK) {fputs("AI move failed\n",stderr);return 1;}
            printf("AI: %c%d\n",'A'+p.x,SIZE-p.y);
            continue;
        }
        printf("%s (coordinate, U undo, R restart, %sQ quit): ",g.result==PLAYING?(next_player(&g)==BLACK?"BLACK":"WHITE"):"GAME OVER",!ai?"T draw, ":"");
        fflush(stdout);
        if(!fgets(line,sizeof line,stdin)) break;
        int k=toupper((unsigned char)line[0]);
        if(k=='Q') break;
        if(k=='R') {
            printf("Restart? Y/N: ");fflush(stdout);
            if(fgets(line,sizeof line,stdin) && toupper((unsigned char)line[0])=='Y') g=(Game){0};
            continue;
        }
        if(k=='T' && !ai && g.result==PLAYING) {
            printf("Other player agrees to draw? Y/N: ");fflush(stdout);
            if(fgets(line,sizeof line,stdin) && toupper((unsigned char)line[0])=='Y') g.result=DRAW;
            continue;
        }
        if(k=='U') {
            if(g.count>(ai==BLACK?1:0)) {
                do {undo(&g);} while(g.count && ai && next_player(&g)==ai);
            } else puts("Nothing to undo.");
            continue;
        }
        int a=parse(line);
        MoveStatus r=a<0?OUTSIDE:play(&g,(Point){a%SIZE,a/SIZE});
        if(r!=OK) puts(r==NEED_CENTER?"First move must be H8.":"Invalid or occupied point.");
    }
    return 0;
}
