/* 威胁空间搜索。只缓存已经完成的证明或反证，不缓存网络评估值。 */
#include "ai.h"
#include <stdint.h>
#include <string.h>
#include <limits.h>

enum { SLOTS=1<<20, LOCKS=1<<14, MISS=-3, UNKNOWN=-2, NO_LINE=-1 };
typedef struct {
    uint64_t hash, bits[2][4];
} Key;
typedef struct {
    Key key;
    int16_t answer;
    uint8_t win_depth, mode, miss_depth;
} Entry;
typedef struct {
    Key key;
    int left, mode;
    uint64_t probes, hits, writes, cuts;
} Context;
static Entry table[SLOTS];
static uint64_t totals[4];

uint64_t threat_stat(int i) {
    if(i==4) return SLOTS;
    if(i==5) return sizeof(table);
    return (unsigned)i<4 ? totals[i] : 0;
}
static uint64_t random_key(uint64_t x) {
    x+=UINT64_C(0x9e3779b97f4a7c15);
    x=(x^(x>>30))*UINT64_C(0xbf58476d1ce4e5b9);
    x=(x^(x>>27))*UINT64_C(0x94d049bb133111eb);
    return x^(x>>31);
}
static void toggle(Key *key,int a,Stone stone) {
    key->hash^=random_key((uint64_t)(2*a+stone));
    key->bits[stone-1][a/64]^=UINT64_C(1)<<(a%64);
}
static Point point(int a) { return (Point){a%SIZE,a/SIZE}; }
static Result victory(Stone s) { return s==BLACK?BLACK_WIN:WHITE_WIN; }
static bool inside(int x,int y) { return (unsigned)x<SIZE && (unsigned)y<SIZE; }
static void push(Context *c,Game *g,int a) {
    Stone s=next_player(g);
    play(g,point(a));
    toggle(&c->key,a,s);
}
static void pop(Context *c,Game *g,int a) {
    undo(g);
    toggle(&c->key,a,next_player(g));
}

/* 核对完整棋盘，避免哈希碰撞导致错误命中。本程序单线程运行。 */
/* 缓存查过的棋盘。深度不够或棋盘不一致时重新搜索。 */
static int cache(Context *c,int depth,int answer) {
    uint64_t h=c->key.hash;
    unsigned i=(unsigned)(h^(h>>32))&(SLOTS-1);
    if(answer==MISS) c->probes++;
    Entry *e=&table[i];
    int found=MISS;
    bool same=(e->win_depth || e->miss_depth) && e->mode==c->mode && e->key.hash==h &&
              !memcmp(e->key.bits,c->key.bits,sizeof(c->key.bits));
    if(answer==MISS) {
        if(same && ((e->win_depth && e->win_depth<=depth) || e->miss_depth>=depth)) {
            found=e->miss_depth>=depth?NO_LINE:e->answer;
            c->hits++;
        }
    } else {
        /* 浅层找不到杀法和深层找到必胜可以同时成立。 */
        if(!same) *e=(Entry){.key=c->key,.mode=(uint8_t)c->mode};
        if(answer>=0 && (!e->win_depth || depth<e->win_depth)) {
            e->answer=(int16_t)answer;
            e->win_depth=(uint8_t)depth;
            c->writes++;
        } else if(answer==NO_LINE && depth>e->miss_depth) {
            e->miss_depth=(uint8_t)depth;
            c->writes++;
        }
    }
    return found;
}

typedef struct {
    int win, second, enemy;
    unsigned char four[CAPACITY],three[CAPACITY],counter[CAPACITY];
} Patterns;

/* 扫描五格棋型，寻找连五和成四的候选点。六格棋型用于发现连续三和跳三，延伸落子的合法性另行检查。 */
static const int dx[]={1,0,1,1},dy[]={0,1,1,-1};
/* 查看当前盘面有哪些连续四和活三候选。 */
static void scan(const Board *b,Stone us,Patterns *p) {
    memset(p,0,sizeof(*p));
    p->win=p->second=p->enemy=-1;
    for(int d=0;d<4;d++) {
        int u=dx[d],v=dy[d];
        for(int y=0;y<SIZE;y++) for(int x=0;x<SIZE;x++) {
            if(!inside(x+4*u,y+4*v)) continue;
            int gap[5],n=0;
            Stone color=EMPTY;
            for(int k=0;k<5;k++) {
                Stone s=b->cell[y+k*v][x+k*u];
                if(!s) gap[n++]=(y+k*v)*SIZE+x+k*u;
                else if(color && s!=color) { n=5; break; }
                else color=s;
            }
            if(n<1 || n>3) continue;
            if(color==BLACK &&
              ((inside(x-u,y-v) && b->cell[y-v][x-u]==BLACK) ||
               (inside(x+5*u,y+5*v) && b->cell[y+5*v][x+5*u]==BLACK))) continue;
            if(n==1) {
                if(color!=us) p->enemy=gap[0];
                else if(p->win<0) p->win=gap[0];
                else if(p->win!=gap[0]) p->second=gap[0];
            } else if(n==2) {
                unsigned char *scores=color==us?p->four:p->counter;
                scores[gap[0]]++;
                scores[gap[1]]++;
            } else if(color==us && !b->cell[y][x] &&
                      inside(x+5*u,y+5*v) && !b->cell[y+5*v][x+5*u]) {
                p->three[gap[1]]|=1<<d;
                p->three[gap[2]]|=1<<d;
            }
        }
    }
}

/* 检查经过刚才落子的合法活四延伸，标记两端和空位以安排防守顺序。 */
static bool live_three(Board *b,int a,Stone s,unsigned mask,unsigned char *blocks) {
    bool found=false;
    for(int d=0;d<4;d++) if(mask&(1u<<d)) {
        int u=dx[d],v=dy[d],stride=v*SIZE+u;
        for(int j=1;j<=4;j++) {
            int x=a%SIZE-j*u,y=a/SIZE-j*v;
            if(!inside(x,y)||!inside(x+5*u,y+5*v)||b->cell[y][x]||b->cell[y+5*v][x+5*u]) continue;
            if(s==BLACK && ((inside(x-u,y-v)&&b->cell[y-v][x-u]==BLACK)||
                (inside(x+6*u,y+6*v)&&b->cell[y+6*v][x+6*u]==BLACK))) continue;
            int gap=-1;
            for(int k=1;k<=4;k++) {
                Stone t=b->cell[y+k*v][x+k*u];
                if(t==s) continue;
                if(t || gap!=-1) { gap=-2; break; }
                gap=k;
            }
            if(gap<0) continue;
            int base=y*SIZE+x,ext=base+gap*stride;
            Stone *cell=&b->cell[ext/SIZE][ext%SIZE];
            *cell=s;
            Result r=judge(b,point(ext));
            *cell=EMPTY;
            if(r!=PLAYING) continue;
            found=true;
            blocks[base]=blocks[ext]=blocks[base+5*stride]=1;
        }
    }
    return found;
}

static int prove(Context *,Game *,int);
static int defend(Context *c,Game *g,int depth,int move,unsigned mask) {
    Stone them=next_player(g),us=them==BLACK?WHITE:BLACK;
    Patterns p;
    scan(&g->board,us,&p);
    if(p.enemy>=0) return NO_LINE;
    if(p.second>=0) return move; /* 无法同时堵住两个不同的获胜点 */
    unsigned char blocks[CAPACITY]={0};
    if(p.win<0 && (!c->mode || depth<5 || !mask ||
        !live_three(&g->board,move,us,mask,blocks))) return NO_LINE;
    /* 面对立即连五只需检查封堵点。面对活三时检查所有空位，包括反冲四、远处落点和禁手。 */
    for(int pass=0;pass<(p.win>=0?1:3);pass++) {
        int begin=p.win>=0?p.win:0,end=p.win>=0?p.win+1:CAPACITY;
        for(int a=begin;a<end;a++) {
            if(g->board.cell[a/SIZE][a%SIZE]) continue;
            if(p.win<0 && (blocks[a]?0:p.counter[a]?1:2)!=pass) continue;
            if(c->left<=0) return UNKNOWN;
            push(c,g,a);
            int r;
            if(g->result==PLAYING) r=prove(c,g,depth-2);
            else r=(g->result==DRAW || g->result==victory(them))?NO_LINE:move;
            pop(c,g,a);
            if(r<0) return r;
        }
    }
    return move;
}

/* 尝试连续进攻，并检查对手能否防住。 */
static int prove(Context *c,Game *g,int depth) {
    if(--c->left<0) return UNKNOWN;
    int answer=cache(c,depth,MISS);
    if(answer!=MISS) return answer;
    Stone us=next_player(g);
    Patterns p;
    scan(&g->board,us,&p);
    answer=p.win;
    if(answer<0 && depth>=3) {
        /* 不人为限制一条进攻路线中活三的数量。 */
        int passes=c->mode && depth>=5 ? 4:2;
        for(int pass=0;pass<passes && answer<0;pass++) {
            for(int a=0;a<CAPACITY;a++) {
                if(p.enemy>=0 && a!=p.enemy) continue;
                unsigned t=p.three[a];
                int rank=p.four[a]>=2?0:p.four[a]?1:(t&(t-1))?2:t?3:4;
                if(rank!=pass) continue;
                if(--c->left<0) return UNKNOWN;
                push(c,g,a);
                int r=g->result==PLAYING?defend(c,g,depth,a,t):
                      g->result==victory(us)?a:NO_LINE;
                pop(c,g,a);
                if(r==UNKNOWN) return UNKNOWN;
                if(r>=0) { answer=a;break; }
            }
        }
    }
    cache(c,depth,answer);
    return answer;
}

int threat_move(const Game *src,int depth,int budget,int vct) {
    if(!src || src->result!=PLAYING || src->count<4 || depth<1 ||
       depth>PV_DEPTH_LIMIT || budget<=0) return -1;
    Game g=*src;
    Context c={.left=budget,.mode=!!vct};
    c.key.hash=random_key(500+2*next_player(src)+c.mode);
    for(int a=0;a<CAPACITY;a++) {
        Stone s=g.board.cell[a/SIZE][a%SIZE];
        if(s) toggle(&c.key,a,s);
    }
    int result=prove(&c,&g,depth);
    uint64_t values[]={c.probes,c.hits,c.writes,result==UNKNOWN};
    for(int i=0;i<4;i++) totals[i] += values[i];
    return result;
}

/* 找到已证明的必胜手才返回坐标。 */
int threat_attack(const Game *g) {
    int a=threat_move(g,11,900,0);
    if(a>=0 || g->count<7) return a;
    /* 逐层加深搜索，避免复杂局面耗尽预算时错过浅层杀法。 */
    for(int depth=5;depth<=13;depth+=2) {
        a=threat_move(g,depth,1800,1);
        if(a>=0 || a==UNKNOWN) break;
    }
    return a;
}

/* 检查落子后对手有没有直接杀法。 */
int threat_defend(const Game *src,int best,const float *bias,float *visits) {
    if(src->count<6) return best;
    Game g=*src;
    int a=best;
    unsigned char rejected[CAPACITY]={0};
    for(int n=0;n<CAPACITY;n++) {
        if(play(&g,point(a))!=OK) return best;
        int reply=-1;
        if(g.result==PLAYING) {
            reply=threat_move(&g,9,100,0);
            if(reply<0) reply=threat_move(&g,7,650,1);
        }
        undo(&g);
        if(reply<0) {
            if(n) {
                memset(visits,0,CAPACITY*sizeof(float));
                visits[a]=1;
            }
            return a;
        }
        rejected[a]=1;
        a=-1;
        for(int i=0;i<CAPACITY;i++) {
            if(rejected[i] || bias[i]==MASKED) continue;
            if(a<0 || visits[i]>visits[a] ||
               (visits[i]==visits[a] && bias[i]>bias[a])) a=i;
        }
        if(a<0) break;
    }
    return best;
}
