#ifndef AI_H
#define AI_H
#include "renju.h"
#include <stdint.h>

enum { PLANES = 8, CHANNELS = 32, PARAMETERS = 90915 };
enum { PV_DEPTH_LIMIT = 32, DEFAULT_SIMS = 64, MAX_SIMS = 4096 };
#define MASKED (-1.0e9f)

typedef struct { float w[PARAMETERS]; } Model;
typedef struct Tree Tree;

bool model_load(Model *model, const char *path);
float evaluate_net(const Model *model, const float *input, float *output);
float res_policy(const Game *game, const Model *model, float *input, float *prior, float *scores);
Tree *tree_new(int budget);
int pv_search(Tree *tree, const Game *game, const Model *model, int sims,
              float *input, float *bias, float *visits, const float *noise);
Point ai_move(const Game *game, const Model *model, int sims);

uint64_t threat_stat(int index);
int threat_attack(const Game *game);
int threat_move(const Game *game, int depth, int budget, int vct);
int threat_defend(const Game *game, int best, const float *bias, float *visits);
#endif
