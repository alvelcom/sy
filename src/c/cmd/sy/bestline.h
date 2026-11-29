#pragma once

#include "core/interface.h"

typedef struct {
    Str text; // full text of the command line

    Str display;
    Str description; 
} Completion;
TYPE_INFO_PROTO(Completion);
DEFINE_SLICE(Completion, Completions);
DEFINE_TUPLE2(Completions, Freer);

typedef struct {
    Str         text;
    Completions completions;
    Freer       freer;
} CompleteResult;

INTERFACE(Completer)
    CompleteResult (*Complete)(void *self, Str in, i32 pos);
END_INTERFACE

extern Completer bestlineCompleter;

typedef char *(bestlineHintsCallback)(const char *, const char **, const char **);
typedef void(bestlineFreeHintsCallback)(void *);
typedef unsigned(bestlineXlatCallback)(unsigned);

void bestlineSetHintsCallback(bestlineHintsCallback *);
void bestlineSetFreeHintsCallback(bestlineFreeHintsCallback *);
void bestlineSetXlatCallback(bestlineXlatCallback *);

typedef enum {
    BL_OK,
    BL_ERROR, // ERROR or EOF
    BL_INT,
} bestlineStatus;

char *bestlineWithHistory(const char *prompt, const char *prog, bestlineStatus *ret);
int bestlineHistoryAdd(const char *);
int bestlineHistoryLoad(const char *);
int bestlineHistorySave(const char *);
void bestlineBalanceMode(char);
void bestlineEmacsMode(char);
void bestlineClearScreen(int);
void bestlineDisableRawMode(void);
void bestlineFree(void *);
void bestlineHistoryFree(void);
void bestlineLlamaMode(char);
void bestlineMaskModeDisable(void);
void bestlineMaskModeEnable(void);

long bestlineReadCharacter(int, char *, unsigned long);

