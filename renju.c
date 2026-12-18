#include "renju.h"

static const Point axes[] = {{1,0}, {0,1}, {1,1}, {1,-1}};

static Point offset(Point p, Point d, int n)
{
    return (Point){p.x + d.x * n, p.y + d.y * n};
}

static bool inside(Point p)
{
    return p.x >= 0 && p.x < SIZE && p.y >= 0 && p.y < SIZE;
}

static bool is(const Board *b, Point p, Stone s)
{
    return inside(p) && b->cell[p.y][p.x] == s;
}

static int run(const Board *b, Point p, Point d)
{
    Stone s = b->cell[p.y][p.x];
    int n = 1;
    for (int sign = -1; sign <= 1; sign += 2)
        for (int i = sign; is(b, offset(p, d, i), s); i += sign)
            ++n;
    return n;
}

/* 五格棋型两端不能再连接黑棋。 */
static bool exact_span(const Board *b, Point p, Point d, int start)
{
    return !is(b, offset(p,d,start-1), BLACK) &&
           !is(b, offset(p,d,start+5), BLACK);
}

/* 查找包含 p 的棋型中的唯一空位。掩码记录棋子位置，使活四的两个端点只计作一个四。 */
static unsigned pattern(const Board *b, Point p, Point d, int start,
                        int length, Point *gap)
{
    unsigned mask = 0;
    bool found = false;
    for (int i = start; i < start + length; ++i) {
        Point q = offset(p,d,i);
        if (is(b,q,BLACK)) {
            mask |= 1u << (i + 4);
        } else if (!found && is(b,q,EMPTY)) {
            *gap = q;
            found = true;
        } else {
            return 0;
        }
    }
    return found ? mask : 0;
}

static int fours(const Board *b, Point p, Point d)
{
    unsigned first = 0;
    for (int i = -4; i <= 0; ++i) {
        Point gap;
        unsigned mask = pattern(b,p,d,i,5,&gap);
        if (!mask || !exact_span(b,p,d,i)) continue;
        if (first && first != mask) return 2;
        first = mask;
    }
    return first != 0;
}

static int threes(Board *b, Point p, Point d)
{
    unsigned first = 0;
    for (int i = -3; i <= 0; ++i) {
        Point gap;
        unsigned mask = pattern(b,p,d,i,4,&gap);
        if (!mask || mask == first) continue;
        /* 延伸后两端都必须能够形成恰好五连。 */
        if (!is(b,offset(p,d,i-1),EMPTY) || !is(b,offset(p,d,i+4),EMPTY) ||
            !exact_span(b,p,d,i-1) || !exact_span(b,p,d,i)) continue;

        /* 递归试下一个空位。直接获胜或触发禁手的延伸不能用于构成活三。 */
        b->cell[gap.y][gap.x] = BLACK;
        Result extension = judge(b,gap);
        b->cell[gap.y][gap.x] = EMPTY;
        if (extension != PLAYING) continue;
        if (first) return 2;
        first = mask;
    }
    return first != 0;
}

/* 判断刚落下的棋子有没有连五或触发禁手。 */
Result judge(Board *b, Point p)
{
    if (!inside(p) || is(b,p,EMPTY)) return PLAYING;
    bool white = is(b,p,WHITE), long_line = false;
    for (int i = 0; i < 4; ++i) {
        int n = run(b,p,axes[i]);
        if (white && n >= 5) return WHITE_WIN;
        if (n == 5) return BLACK_WIN;
        if (n > 5) long_line = true;
    }
    if (white) return PLAYING;
    if (long_line) return OVERLINE;

    int count = 0;
    for (int i = 0; i < 4; ++i)
        if ((count += fours(b,p,axes[i])) >= 2) return DOUBLE_FOUR;
    count = 0;
    for (int i = 0; i < 4; ++i)
        if ((count += threes(b,p,axes[i])) >= 2) return DOUBLE_THREE;
    return PLAYING;
}

Stone next_player(const Game *g)
{
    return g->count % 2 ? WHITE : BLACK;
}

/* 先检查位置，再落子并更新胜负。 */
MoveStatus play(Game *g, Point p)
{
    if (g->result != PLAYING) return FINISHED;
    if (!inside(p)) return OUTSIDE;
    if (!is(&g->board,p,EMPTY)) return OCCUPIED;
    if (!g->count && (p.x != CENTER || p.y != CENTER)) return NEED_CENTER;
    g->board.cell[p.y][p.x] = next_player(g);
    g->moves[g->count++] = p;
    g->result = judge(&g->board,p);
    if (g->result == PLAYING && g->count == CAPACITY) g->result = DRAW;
    return OK;
}

/* 撤销最近一步，恢复到可以继续落子的状态。 */
bool undo(Game *g)
{
    if (!g->count) return false;
    Point p = g->moves[--g->count];
    g->board.cell[p.y][p.x] = EMPTY;
    g->result = PLAYING;
    return true;
}
