#ifndef cyarg_routine_h
#define cyarg_routine_h

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "value.h"

#include <inttypes.h>

#ifdef DEBUG_ROUTINE_STACK
#include <assert.h>
#define RS_ENTRY        size_t _rs_entry_ = routineStackSize(routine)
#define RS_EXIT(EX)     do { assert(routineStackSize(routine) - _rs_entry_ - (EX) == 0); } while (0)
#else
#define RS_ENTRY
#define RS_EXIT(EX) do;while(0)
#endif

typedef struct ObjRoutine ObjRoutine;
typedef struct ObjClosure ObjClosure;
typedef struct ObjUpvalue ObjUpvalue;
typedef struct ValueCell ValueCell;
typedef struct CallFrame CallFrame;

void initRoutine(ObjRoutine* routine);
ObjRoutine* newRoutine();
void freeRoutine(ObjRoutine* routine);
void resetRoutine(ObjRoutine* routine);

bool bindEntryFn(ObjRoutine* routine, ObjClosure* closure);
void bindEntryArgs(ObjRoutine* routine, Value entryArg);
void pushEntryElements(ObjRoutine* routine);
void enterEntryFunction(ObjRoutine* routine);
ValueCell* frameSlot(ObjRoutine* routine, CallFrame* frame, size_t index);

bool pinRoutine(ObjRoutine* routine, uintptr_t* address);
void runAndRenter(ObjRoutine* routine);

bool resumeRoutine(ObjRoutine* context, ObjRoutine* target, size_t argCount);
void yieldFromRoutine(ObjRoutine* routine);
int op_return(ObjRoutine* routine, CallFrame* frame);
void op_close_upvalues(ObjRoutine* routine);
bool startRoutine(ObjRoutine* context, ObjRoutine* target, size_t argCount);
bool receiveFromRoutine(ObjRoutine* context, ObjRoutine* target);
void op_error(ObjRoutine* routine);

void routineNewFrame(ObjRoutine* routine, ObjClosure* closure, int argCount);
ObjUpvalue* routineCaptureFrameUpvalue(ObjRoutine* routine, uint8_t frameIndex);
CallFrame* routineCurrentFrame(ObjRoutine* routine);

void routineSetStateRunning(ObjRoutine* routine);
bool routineSuspendedOrUnbound(const ObjRoutine* routine);
bool routineErrorState(const ObjRoutine* routine);
int routineArity(const ObjRoutine* routine);

size_t routineStackSize(const ObjRoutine* routine);
bool routineStackOverflow(ObjRoutine* routine);


void push(ObjRoutine* routine, Value value);
void pushTyped(ObjRoutine* routine, Value value, Value type);
Value pop(ObjRoutine* routine);
void pop1(ObjRoutine* routine);
void popN(ObjRoutine* routine, size_t count);
void popNBehindTop(ObjRoutine* routine, size_t count);
void popFrame(ObjRoutine* routine, CallFrame* frame);
Value peek(ObjRoutine* routine, int distance);
ValueCell* peekCell(ObjRoutine* routine, int distance);

void runtimeError(ObjRoutine* routine, const char* format, ...);

void traceExecutionIfEnabled(ObjRoutine* routine);

ObjString* routineToString(Value routine);

#endif
