#ifndef cyarg_object_gc_h
#define cyarg_object_gc_h

#include "value.h"
#include "vm_mutex.h"

#if DEBUG_GC_ALLOC
#include "stdio.h"
inline static void tr_debug_print(char const *f, int l, int e, size_t i, size_t o) {
    fprintf(stderr, "%s(%d) Tex:%d unowned count:%zu->%zu\n", f, l, e, i, o);
}
#define TR_ENTRY            size_t _tr_entry_ = gcUnownedCount()
#define TR_EXIT(EX)         do { size_t _tr_exit_ = gcUnownedCount(); \
                                 if (_tr_exit_ - _tr_entry_ - (EX) != 0) tr_debug_print(__FILE__, __LINE__, (int)(EX), _tr_entry_, _tr_exit_); } while (0)
#define TR_EXITR(EXL, EXH)  do { size_t _tr_exit_ = gcUnownedCount(); int diff =  (int)_tr_exit_ - (int)_tr_entry_; \
                                 if (diff < (EXL) || diff > (EXH)) tr_debug_print(__FILE__, __LINE__, (int)(EXH), _tr_entry_, _tr_exit_); } while (0)
#else
#define TR_ENTRY
#define TR_EXIT(EX) do;while(0)
#define TR_EXITR(EXL, EXH) do;while(0)
#endif

typedef struct Obj Obj;

// GC startup
void vm_objects_init(vm_mutex* mutex);

void gc_register_object(Obj* object);
void gc_register_unowned_object(Obj *object);
void gc_own_object(Obj const* object);
void gc_disown_object(Obj const* object);

// debug support
void gc_objects_now(void);

size_t gcUnownedCount(void);

// shutdown, freeing all GC managed objects
void vm_objects_free();

void pinObj(Obj* object);

#endif // cyarg_object_gc_h
