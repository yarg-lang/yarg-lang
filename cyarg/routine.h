#ifndef cyarg_routine_h
#define cyarg_routine_h

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "value.h"

typedef struct ObjClosure ObjClosure;
typedef struct ObjUpvalue ObjUpvalue;
typedef struct ObjRoutine ObjRoutine;
typedef struct CallFrame CallFrame;
typedef struct ValueCell ValueCell;

void initRoutine(ObjRoutine* routine);
ObjRoutine* newRoutine();
void freeRoutine(ObjRoutine* routine);
void resetRoutine(ObjRoutine* routine);

bool bindEntryFn(ObjRoutine* routine, ObjClosure* closure);
void bindEntryArgs(ObjRoutine* routine, Value entryArg);
void pushEntryElements(ObjRoutine* routine);
void enterEntryFunction(ObjRoutine* routine);
ValueCell* frameSlot(ObjRoutine* routine, CallFrame* frame, size_t index);
size_t stackOffsetOf(CallFrame* frame, size_t frameIndex);

bool pinRoutine(ObjRoutine* routine, uintptr_t* address);
void runAndRenter(ObjRoutine* routine);

bool resumeRoutine(ObjRoutine* context, ObjRoutine* target, size_t argCount);
void yieldFromRoutine(ObjRoutine* routine);
int op_return(ObjRoutine* routine, CallFrame* frame);
void op_close_upvalues(ObjRoutine* routine);
bool startRoutine(ObjRoutine* context, ObjRoutine* target, size_t argCount);
bool receiveFromRoutine(ObjRoutine* context, ObjRoutine* target);

void routineNewFrame(ObjRoutine* routine, ObjClosure* closure, int argCount);
void routineCaptureUpvalue(ObjRoutine* routine, ObjClosure* closure, int upValueIndex, bool isLocal, CallFrame* frame, uint8_t frameIndex);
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
void popN(ObjRoutine* routine, size_t count);
void popFrame(ObjRoutine* routine, CallFrame* frame);
Value peek(ObjRoutine* routine, int distance);
ValueCell* peekCell(ObjRoutine* routine, int distance);

void runtimeError(ObjRoutine* routine, const char* format, ...);

void traceExecutionIfEnabled(ObjRoutine* routine);

ObjString* routineToString(Value routine);

#endif
