#include "ai.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>


_Static_assert(sizeof(float) == 4, "model requires float32");

#define MAGIC "RENJUL01"
static float activate(float x) { return x < 0 ? 0.01f*x : x; }

/* 从 model.bin 读入训练好的网络参数。 */
bool model_load(Model *m, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    char magic[8];
    unsigned char bytes[4 * PARAMETERS];
    bool ok = fread(magic,1,8,f) == 8 && memcmp(magic,MAGIC,8) == 0 &&
              fread(bytes,1,sizeof bytes,f) == sizeof bytes &&
              fgetc(f) == EOF && !ferror(f);
    fclose(f);
    if (!ok) return false;
    for (int i = 0; i < PARAMETERS; ++i) {
        const unsigned char *p = bytes + 4*i;
        uint32_t bits = p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
        memcpy(&m->w[i], &bits, sizeof bits);
        if (!isfinite(m->w[i]) || fabsf(m->w[i]) > 100.f) return false;
    }
    return true;
}

/* 卷积保持棋盘大小，通道放在最后。权重按方向、输入通道、输出通道排列，后面是偏置。 */
/* 卷积：用周围的棋盘信息计算每个位置的特征。 */
static const float *conv(const float *src, int channels, const float *w, float *dst, bool relu_on)
{
    const float *bias = w + 9*channels*CHANNELS;
    for (int y = 0; y < SIZE; ++y) {
        for (int x = 0; x < SIZE; ++x, dst += CHANNELS) {
            for (int j = 0; j < CHANNELS; j++) {
                dst[j] = bias[j];
            }
            for (int dy = -1; dy <= 1; ++dy) {
                if (y+dy < 0 || y+dy >= SIZE) continue;
                for (int dx = -1; dx <= 1; ++dx) {
                    if (x+dx < 0 || x+dx >= SIZE) continue;
                    const float *in = src + ((y+dy)*SIZE+x+dx)*channels;
                    const float *k = w + ((dy+1)*3+dx+1)*channels*CHANNELS;
                    for (int c = 0; c < channels; ++c, k += CHANNELS) {
                        if (in[c] == 0) continue;
                        for (int j = 0; j < CHANNELS; j++) {
                            dst[j] = dst[j] + in[c] * k[j];
                        }
                    }
                }
            }

            for (int j = 0; j < CHANNELS; ++j)
                if (relu_on) dst[j] = activate(dst[j]);
        }
    }
    return bias + CHANNELS;
}

/* 训练时的批归一化参数已经合并到模型权重中。 */
/* 前向计算两个结果：每个落点的分数和当前局面的价值。 */
float evaluate_net(const Model *m, const float *input, float *output)
{
    float a[CAPACITY*CHANNELS], b[CAPACITY*CHANNELS], c[CAPACITY*CHANNELS];
    const float *w = conv(input,PLANES,m->w,a,true);
    for (int block=0; block<4; ++block) {
        w = conv(a,CHANNELS,w,b,true);
        w = conv(b,CHANNELS,w,c,false);
        for (int i=0; i<CAPACITY*CHANNELS; ++i)
            a[i] = activate(a[i]+c[i]);
    }
    float v[CAPACITY];
    for (int i=0; i<CAPACITY; ++i) {
        float z = w[32], h = w[65];
        for (int j=0; j<32; ++j) {
            z += a[i*32+j]*w[j];
            h += a[i*32+j]*w[33+j];
        }
        output[i] = z;
        v[i] = activate(h);
    }
    w += 66;
    const float *bias = w+64*CAPACITY, *last = bias+64;
    float score = last[64];
    for (int j=0; j<64; ++j) {
        float h = bias[j];
        for (int i=0; i<CAPACITY; ++i) h += v[i]*w[j*CAPACITY+i];
        score += activate(h)*last[j];
    }
    return tanhf(score);
}

/* 根据没有被对方堵住的五格棋型增加分数，多个棋型交叉时分数累加。 */
static void windows(const Game *g, float *prior)
{
    static const Point dirs[] = {{1,0},{0,1},{1,1},{1,-1}};
    static const float attack[] = {0, .16f, .85f, 3.f, 0, 0};
    static const float defend[] = {0, .13f, .67f, 2.5f, 0, 0};
    Stone us = next_player(g);
    for (int d = 0; d < 4; ++d) {
        int dx = dirs[d].x, dy = dirs[d].y;
        for (int y = 0; y < SIZE; ++y) {
            if (y+4*dy < 0 || y+4*dy >= SIZE) continue;
            for (int x = 0; x+4*dx < SIZE; ++x) {
                int mine = 0, theirs = 0;
                for (int k = 0; k < 5; ++k) {
                    Stone s = g->board.cell[y+k*dy][x+k*dx];
                    if (s == us) ++mine;
                    else if (s != EMPTY) ++theirs;
                }
                if (mine && theirs) continue;
                float bonus = attack[mine] + defend[theirs];
                for (int k = 0; k < 5; ++k)
                    prior[(y+k*dy)*SIZE+x+k*dx] += bonus;
            }
        }
    }
}

static bool on_board(int x,int y) {
    return x>=0 && x<SIZE && y>=0 && y<SIZE;
}

/* 扫描含三个棋子的五格棋型。活四的两端都必须能获胜，黑棋还要排除长连。 */
static void tactics(const Game *g, int *rank, float *prior, const bool *black_ok)
{
    const int dx[]={1,0,1,1}, dy[]={0,1,1,-1};
    bool attack[CAPACITY]={0}, counter[CAPACITY]={0};
    int blocks[CAPACITY]={0}, threats=0;
    Stone us=next_player(g);
    for(int d=0;d<4;d++) for(int y=0;y<SIZE;y++) for(int x=0;x<SIZE;x++) {
        int u=dx[d], v=dy[d];
        if(!on_board(x+4*u,y+4*v)) continue;
        int gaps[2], n=0;
        Stone color=EMPTY;
        for(int k=0;k<5;k++) {
            Stone s=g->board.cell[y+k*v][x+k*u];
            if(!s) {
                if(n==2) {n=3;break;}
                gaps[n++]=k;
            } else if(color && color!=s) {n=3;break;}
            else color=s;
        }
        if(n!=2) continue;
        int left=x-u, top=y-v, right=x+5*u, bottom=y+5*v;
        if(color==BLACK && ((on_board(left,top) && g->board.cell[top][left]==BLACK) ||
           (on_board(right,bottom) && g->board.cell[bottom][right]==BLACK))) continue;
        int base=y*SIZE+x, stride=v*SIZE+u;
        for(int j=0;j<2;j++) {
            int a=base+gaps[j]*stride;
            if(color==BLACK && !black_ok[a]) continue;
            if(color==us) counter[a]=true;
            /* 通过右端完成点识别活四，避免重复计数。 */
            if(gaps[1-j]!=4 || !on_board(left,top) || g->board.cell[top][left]) continue;
            if(color==BLACK && on_board(left-u,top-v) &&
               g->board.cell[top-v][left-u]==BLACK) continue;
            if(color==us) attack[a]=true;
            else {
                ++threats;
                ++blocks[a];
                ++blocks[base-stride];
                ++blocks[base+4*stride];
            }
        }
    }
    int best=0;
    for(int i=0;i<CAPACITY;i++) if(rank[i]==2) {
        if(attack[i]) rank[i]=4;
        else if(threats && (blocks[i]==threats || counter[i])) rank[i]=3;
        if(blocks[i]>best) best=blocks[i];
    }
    if(threats && best<threats)
        for(int i=0;i<CAPACITY;i++) if(rank[i]==2) prior[i]+=2.f*blocks[i];
}

/* 生成网络输入，结合棋型和禁手筛选候选点。 */
float res_policy(const Game *g, const Model *m, float *input, float *prior, float *scores)
{
    Stone us = next_player(g), them = us == BLACK ? WHITE : BLACK;
    Board board = g->board;
    int rank[CAPACITY] = {0}, best = 0;
    memset(prior,0,CAPACITY*sizeof(float));
    windows(g,prior);
    bool black_ok[CAPACITY]={0};
    for (int i = 0; i < CAPACITY; ++i) {
        Point p = {i%SIZE,i/SIZE};
        Stone *s = &board.cell[p.y][p.x];
        input[PLANES*i] = *s == us;
        input[PLANES*i+1] = *s == them;
        float *f = input+PLANES*i;
        f[2] = !*s;
        f[3] = us == BLACK;
        for (int k=1; k<=2; ++k)
            f[3+k] = g->count >= k && g->moves[g->count-k].x == p.x &&
                                      g->moves[g->count-k].y == p.y;
        f[6] = f[7] = 0;
        if (*s || (!g->count && i != CAPACITY/2)) continue;
        *s = BLACK;
        Result black = judge(&board,p);
        *s = WHITE;
        Result white = judge(&board,p);
        f[6] = black != PLAYING && black != BLACK_WIN;
        black_ok[i] = !f[6];
        f[7] = us == WHITE || !f[6];
        if (!f[7]) rank[i] = 1;
        else if ((us == BLACK ? black : white) != PLAYING) rank[i] = 4;
        else rank[i] = (black == BLACK_WIN || white == WHITE_WIN) ? 3 : 2;
        *s = EMPTY;
        if (rank[i] > best) best = rank[i];
    }
    if (best==2 && g->count>=5) {
        tactics(g,rank,prior,black_ok);
        for(int i=0;i<CAPACITY;i++) if(rank[i]>best) best=rank[i];
    }
    float value = evaluate_net(m,input,scores);
    for (int i = 0; i < CAPACITY; ++i) {
        if (!rank[i] || rank[i] < best || g->result != PLAYING)
            prior[i] = scores[i] = MASKED;
        else scores[i] += prior[i];
    }
    return value;
}
