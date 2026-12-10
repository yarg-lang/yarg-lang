#ifndef cyarg_object_gc_h
#define cyarg_object_gc_h

#include "value.h"
#include "vm_mutex.h"

#if DEBUG_GC_TEMP_TRACKING
#include <assert.h>
#define TR_ENTRY            size_t _tr_entry_ = tempRootLevel()
#define TR_EXIT(EX)         do { size_t _tr_exit_ = tempRootLevel(); assert(_tr_exit_ - _tr_entry_ - (EX) == 0); } while (0)
#else
#define TR_ENTRY
#define TR_EXIT(EX) do;while(0)
#endif

typedef struct Obj Obj;

// GC startup
void vm_objects_init(vm_mutex* mutex);

void gc_register_object(Obj* object);

// shutdown, freeing all GC managed objects
void vm_objects_free();

// API for various GC features: temporary root management & pinning of objects

// temporary root management for the garbage collector
void tempRootPush(Value value);
void tempObjRootPush(Obj* object);
Value tempRootPop();
size_t tempRootLevel();

void pinObj(Obj* object);

#endif // cyarg_object_gc_h
