#include "ai.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int child[CAPACITY], count;
    float prob[CAPACITY], sum, baseline;
} Node;

struct Tree {
    int root, used, size, last_depth;
    Node nodes[MAX_SIMS+1];
};

/* 游戏一次只搜索一步，用固定数组保存搜索树。 */
static Tree search_tree;

Tree *tree_new(int budget) {
    if (budget < 0 || budget > MAX_SIMS) return NULL;
    memset(&search_tree, 0, sizeof(search_tree));
    search_tree.size = budget + 1;
    return &search_tree;
}

/* 扩展节点，用神经网络估计落点概率和局面价值。 */
static float expand(Node *n,const Game *g,const Model *m,float *x,float *bias) {
    float z[CAPACITY], high=-INFINITY, total=0;
    float v=res_policy(g,m,x,bias,z);
    n->baseline=v;
    for(int i=0;i<CAPACITY;i++) if(bias[i]!=MASKED && z[i]>high) high=z[i];
    for(int i=0;i<CAPACITY;i++) {
        n->prob[i]=bias[i]==MASKED ? 0 : expf(z[i]-high);
        total+=n->prob[i];
    }
    for(int i=0;i<CAPACITY;i++) n->prob[i]/=total;
    return v;
}

/* 综合胜率和访问次数，选择下一条需要搜索的路线。 */
static int select_edge(Tree *t,Node *n) {
    int best=-1;
    float high=-INFINITY, scale=1.5f*sqrtf(n->count+1);
    for(int i=0;i<CAPACITY;i++) if(n->prob[i]>0) {
        int id=n->child[i];
        int visits=id?t->nodes[id].count:0;
        float q=visits?t->nodes[id].sum/visits:n->baseline;
        float score=q+scale*n->prob[i]/(1+visits);
        if(score>high) { high=score; best=i; }
    }
    return best;
}

/* 搜索树属于一局棋及一份固定权重。 */
/* 多次模拟下棋，最后选择访问次数最多的落点。 */
int pv_search(Tree *t,const Game *g,const Model *m,int sims,float *x,float *bias,
              float *visits,const float *noise) {
    if(!t || g->result!=PLAYING || sims<0 || sims>MAX_SIMS) return -1;
    t->last_depth=0;
    /* 空间不足以容纳下一次搜索时清空搜索树。 */
    if(t->used+sims>=t->size) {
        t->root=t->used=0;
        memset(t->nodes,0,sizeof(Node));
    }
    Node *root=t->nodes+t->root;
    expand(root,g,m,x,bias);
    float total=0;
    int choices=0, best=-1;
    for(int i=0;i<CAPACITY;i++) if(bias[i]!=MASKED) {
        choices++;
        if(noise) total+=noise[i];
        if(best<0 || root->prob[i]>root->prob[best]) best=i;
    }
    memset(visits,0,CAPACITY*sizeof(float));
    if(best<0) return -1;
    if(sims && g->count>=5) {
        int forced=threat_attack(g);
        if(forced>=0) {
            /* 棋型筛选可能排除已证明必胜的点，需要恢复该候选点。 */
            if(bias[forced]==MASKED) bias[forced]=0;
            visits[forced]=sims;
            return forced;
        }
    }
    if(choices==1 || !sims) {
        visits[best]=sims?sims:1;
        return best;
    }
    if(total>0) for(int i=0;i<CAPACITY;i++) if(bias[i]!=MASKED)
        root->prob[i]=.85f*root->prob[i]+.15f*noise[i]/total;
    float tmp[CAPACITY*PLANES], prior[CAPACITY];
    for(int k=0;k<sims;k++) {
        Game s=*g;
        Node *path[CAPACITY+1];
        path[0]=root;
        int depth=0;
        float value;
        for(;;) {
            Node *parent=path[depth];
            int a=select_edge(t,parent);
            if(a<0 || play(&s,(Point){a%SIZE,a/SIZE})!=OK) return -1;
            int *id=&parent->child[a];
            bool fresh=!*id;
            if(fresh) {
                if(t->used+1>=t->size) return -1;
                *id=++t->used;
                memset(t->nodes+*id,0,sizeof(Node));
            }
            Node *node=path[++depth]=t->nodes+*id;
            if(depth > t->last_depth) t->last_depth=depth;
            /* 记录刚刚落子一方视角的价值。 */
            if(s.result!=PLAYING) {
                Stone winner=s.result==BLACK_WIN?BLACK:WHITE;
                value=s.result==DRAW?0:(winner==next_player(&s)?-1:1);
                break;
            }
            if(fresh) {
                value=-expand(node,&s,m,tmp,prior);
                break;
            }
            /* 从当前根节点开始计算深度。新叶子的价值已经在上方扩展时计算。 */
            if(depth>=PV_DEPTH_LIMIT) {
                value=-node->baseline;
                break;
            }
        }
        for(int d=depth;d>=0;--d) {
            path[d]->count++;
            path[d]->sum+=value;
            value=-value;
        }
    }
    for(int i=0;i<CAPACITY;i++) {
        int id=root->child[i];
        if(id) visits[i]=t->nodes[id].count;
        if(visits[i]>visits[best] || (visits[i]==visits[best] &&
           root->prob[i]>root->prob[best])) best=i;
    }
    if(!noise) return threat_defend(g,best,bias,visits);
    return best;
}

/* 对外提供的 AI 落子函数。 */
Point ai_move(const Game *g,const Model *m,int sims) {
    Tree *t=tree_new(sims);
    float x[CAPACITY*PLANES], bias[CAPACITY], visits[CAPACITY];
    int a=pv_search(t,g,m,sims,x,bias,visits,NULL);
    return a<0?(Point){-1,-1}:(Point){a%SIZE,a/SIZE};
}
