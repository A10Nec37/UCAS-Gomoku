#ifndef RENJU_H
#define RENJU_H

#include <stdbool.h>

enum { SIZE = 15, CENTER = SIZE / 2, CAPACITY = SIZE * SIZE };
typedef enum { EMPTY, BLACK, WHITE } Stone;
typedef enum {
    PLAYING, BLACK_WIN, WHITE_WIN, OVERLINE, DOUBLE_FOUR, DOUBLE_THREE, DRAW
} Result;
typedef enum { OK, OUTSIDE, OCCUPIED, NEED_CENTER, FINISHED } MoveStatus;
typedef struct { int x, y; } Point;
typedef struct { Stone cell[SIZE][SIZE]; } Board;
typedef struct {
    Board board;
    Point moves[CAPACITY];
    int count;
    Result result;
} Game;

/* 判断已经落在 p 的棋子，试探落子结束后恢复棋盘。 */
Result judge(Board *board, Point p);
Stone next_player(const Game *game);
MoveStatus play(Game *game, Point p);
bool undo(Game *game);

#endif
