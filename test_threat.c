#include "ai.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static Game setup(const char *moves) {
    Game g={0};
    char x;
    int y,n;
    while(sscanf(moves," %c%d%n",&x,&y,&n)==2) {
        assert(play(&g,(Point){x-'A',SIZE-y})==OK && g.result==PLAYING);
        moves+=n;
    }
    return g;
}

static void check_chain(void) {
    /* G6、H7、I8 形成单个活三，被堵后继续形成威胁。只搜索连续冲四无法证明这两条路线。 */
    Game g=setup("H8 I7 A13 G7 H9 H7 J7 G8 E10 G6 G5");
    int i8=7*SIZE+8, i6=9*SIZE+8;
    assert(threat_move(&g,11,30000,0)==-1);
    assert(threat_move(&g,7,1,1)==-2);
    assert(threat_attack(&g)==i8);
    assert(threat_move(&g,5,30000,1)==-1);
    Game reordered=setup("H8 H7 H9 I7 A13 G7 E10 G6 J7 G8 G5");
    assert(!memcmp(&g.board,&reordered.board,sizeof(Board)));
    assert(threat_move(&reordered,7,1,1)==i8);
    assert(play(&g,(Point){8,7})==OK);
    const Point block[]={{9,6},{5,10}};
    for(int i=0;i<2;i++) {
        Game child=g;
        assert(play(&child,block[i])==OK);
        assert(threat_move(&child,5,30000,0)==-1);
        assert(threat_move(&child,5,30000,1)==i6);
    }
    puts("Repeated threes, transposition, horizon and budget tests passed.");
}

int main(void) {
    check_chain();
    int f6=9*15+5;
    Game g=setup("H8 E6 A1 G6 A3 F5 O1 F7 O3");
    Game copy=g;
    assert(threat_move(&g,5,900,0)<0);
    assert(threat_move(&g,5,2,1)<0);
    assert(threat_move(&g,5,900,1)==f6);
    assert(threat_stat(4)==1048576);
    uint64_t hits=threat_stat(1);
    assert(threat_move(&g,5,1,1)==f6);
    assert(threat_stat(1)==hits+1);
    assert(threat_move(&g,3,900,1)<0);
    assert(threat_move(&g,5,900,0)<0);
    assert(!memcmp(&g,&copy,sizeof(g)));
    g=setup("H8 A1 H10 A3 F9 C1 G9 C3");
    assert(threat_move(&g,11,900,1)!=6*15+7);
    g=setup("H8 E6 A1 G6 A3 H6 D6 F5 O1 F7 O3");
    assert(threat_move(&g,3,900,0)<0);
    assert(threat_move(&g,5,900,0)==f6);
    g=setup("H8 E6 H9 G6 H10 F5 H11 F7 A1");
    assert(threat_move(&g,11,900,1)<0);
    g=setup("H8 E6 A1 G6 A3 H6 D6 F5 O1 F7");
    float bias[CAPACITY],visits[CAPACITY]={0};
    for(int i=0;i<CAPACITY;i++) bias[i]=MASKED;
    bias[0]=bias[f6]=0;
    visits[0]=64;
    assert(threat_defend(&g,0,bias,visits)==f6);
    puts("VCF, VCT, budget, counter-win, defense and immutability passed.");
}
