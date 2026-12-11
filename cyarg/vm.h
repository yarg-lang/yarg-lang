#ifndef cyarg_vm_h
#define cyarg_vm_h

#include "object.h"
#include "memory.h"
#include "object_gc.h"
#include "yargobject.h"
#include "table.h"
#include "stringstore.h"
#include "keyvaluestore.h"
#include "value.h"
#include "vm-result.h"
#include "objroutine.h" // this is needed by VM.core0 but accessing members may cause race conditions
#include "routine.h"
#include "vm_mutex.h"

#define MAX_PINNED_ROUTINES 10

typedef void (*PinnedRoutineHandler)(void);

typedef struct {
    ObjRoutine core0;
    ObjFunction bootFunction;
    ObjRoutine* core1;

    ObjRoutine* pinnedRoutines[MAX_PINNED_ROUTINES];
    PinnedRoutineHandler pinnedRoutineHandlers[MAX_PINNED_ROUTINES];
    
    vm_mutex env;
    
    KeyValueStore globals;
    StringStore stringStore;
    ObjString* initString;
    ObjString* thisString;
    ObjString* superString;
    ObjString* emptyString;
    ObjString* libraryPath;

    vm_mutex  mem;
} VM;

extern VM vm;

// two-phase init, broadly get the memory manager up, and then get the yarg env up.
void initVMMemory();
void initVMRuntime();
void freeVM();

InterpretResult bootScript(ObjString* filename);
InterpretResult compileScript(ObjString* filename, Value* compileResult);
InterpretResult bootXIP();

InterpretResult run(ObjRoutine* routine);
bool callfn(ObjRoutine* routine, ObjClosure* closure, int argCount);

bool installPinnedRoutine(ObjRoutine* pinnedRoutine, uintptr_t* address);
bool removePinnedRoutine(uintptr_t address);

void runOnCore1(ObjRoutine* routine);

Value op_len(ObjRoutine* context);

#endif
