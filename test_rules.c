#include "renju.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr,"Line %d failed: %s\n",__LINE__,#expr); exit(1); \
} } while (0)

static Point coord(const char *s)
{
    Point p = {s[0]-'A',SIZE-atoi(s+1)};
    CHECK(p.x >= 0 && p.x < SIZE && p.y >= 0 && p.y < SIZE);
    return p;
}

static void stones(Board *b, const char *list, Stone s)
{
    while (*list) {
        Point p = coord(list);
        CHECK(b->cell[p.y][p.x] == EMPTY);
        b->cell[p.y][p.x] = s;
        list += strcspn(list," ");
        if (*list) ++list;
    }
}

static void position(const char *black, const char *white, const char *last,
                     Result expected)
{
    Board b = {0};
    stones(&b,black,BLACK);
    stones(&b,white,WHITE);
    Board before = b;
    Result actual = judge(&b,coord(last));
    if (actual != expected) {
        fprintf(stderr,"Black [%s] white [%s] last %s: got %d expected %d\n",
                black,white,last,actual,expected);
        exit(1);
    }
    CHECK(!memcmp(b.cell,before.cell,sizeof b.cell));
}

int main(void)
{
    position("F8 G8 H8 I8 J8","","H8",BLACK_WIN);
    position("E8 F8 G8 H8 I8 J8","","H8",OVERLINE);
    position("E8 F8 G8 H8 I8 J8 H6 H7 H9 H10","","H8",BLACK_WIN);
    position("F8 G8 H8 I8 J8 H6 H7 H9 F6 G7 I9","","H8",BLACK_WIN);
    position("","E8 F8 G8 H8 I8 J8","H8",WHITE_WIN);
    position("","G8 H8 I8 H7 H9","H8",PLAYING);
    position("","F8 G8 H8 I8 H6 H7 H9","H8",PLAYING);

    position("G8 H8 I8 H7 H9","","H8",DOUBLE_THREE);
    position("G7 I9 H8 G9 I7","","H8",DOUBLE_THREE);
    position("G8 H8 J8 H7 H9","","H8",DOUBLE_THREE);
    position("G8 H8 J8 H7 H10","","H8",DOUBLE_THREE);
    position("G8 H8 I8 H7 H9","F8","H8",PLAYING);
    position("G8 H8 I8 H7 H9","E8 K8","H8",PLAYING);
    position("A8 B8 C8 B7 B9","","B8",PLAYING);
    position("G8 H8 I8 H7 H9","","I8",PLAYING);
    position("F8 G8 H8 I8 H7 H9","","H8",PLAYING);
    position("F8 G8 H8 I8 H6 H7 H9","","H8",DOUBLE_FOUR);
    position("F8 G8 H8 I8 H6 H7 H9","E8 H5","H8",DOUBLE_FOUR);
    position("D8 E8 F8 H8 J8 K8 L8","","H8",DOUBLE_FOUR);
    position("D8 E8 F8 H8 J8 K8 L8 C8","","H8",PLAYING);

    /* 唯一的水平延伸点 I8 是禁手或直接获胜。 */
    position("G8 H8 J8 H7 H9 I5 I6 I7 I9 I10","","H8",PLAYING);
    position("G8 H8 J8 H7 H9 I5 I6 I7 I9","","H8",PLAYING);
    position("G8 H8 J8 H7 H9 I5 I6 I7","","H8",PLAYING);
    position("G8 H8 J8 H7 H9 I7 I9 G6 I8","","I8",DOUBLE_THREE);
    position("G8 H8 J8 H7 H9 I7 I9 G6","","H8",PLAYING);
    /* 堵住一个嵌套活三后，I8 重新变为合法点。 */
    position("G8 H8 J8 H7 H9 I7 I9 G6","I6","H8",DOUBLE_THREE);
    /* 一端是禁手，但另一端仍可延伸。 */
    position("G8 H8 I8 H7 H9 F5 F6 F7 F9 F10","","H8",DOUBLE_THREE);
    /* 看似活四，但其中一端会形成长连。 */
    position("G8 H8 J8 H7 H9 E8","","H8",PLAYING);

    Game g = {0};
    CHECK(!undo(&g));
    CHECK(play(&g,(Point){-1,0}) == OUTSIDE);
    CHECK(play(&g,coord("A1")) == NEED_CENTER);
    CHECK(play(&g,coord("H8")) == OK);
    CHECK(play(&g,coord("H8")) == OCCUPIED);
    CHECK(next_player(&g) == WHITE && g.count == 1);
    const char *moves[] = {"A1","H10","A2","F9","A3","G9","A4","H9"};
    for (int i = 0; i < 8; ++i) CHECK(play(&g,coord(moves[i])) == OK);
    CHECK(g.result == DOUBLE_THREE);
    CHECK(play(&g,coord("A5")) == FINISHED);
    CHECK(undo(&g) && g.result == PLAYING && next_player(&g) == BLACK);
    CHECK(play(&g,coord("D1")) == OK);
    CHECK(play(&g,coord("A5")) == OK && g.result == WHITE_WIN);
    puts("All rule and game tests passed.");
}
