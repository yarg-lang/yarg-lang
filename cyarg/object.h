#ifndef cyarg_object_h
#define cyarg_object_h

/* Memory Management
 *
 * the VM aims to provide a managed memory system for Obj based memory, and additionally
 * to intercept all C memory allocations in target images.
 * 
 * A goal is for memory allocation required in the langauge to be O(1) and therefore useable
 * in contexts like interrupt response, where predictable time is desired.
 * 
 * There are therefore a suite of C-like memory management functions (see memory.h), and a 
 * garbage collector to manage Obj instances here in object.h.
 * 
 * The system is safe for concurrent access from multiple cores and interrupt contexts. The
 * locking property (non-reentrant mutexes) required on target is preservered on host.
 * 
 * Most VM memory allocation is for Obj instances. Most creation of memory in the vm is
 * therefore through:
 *  vm_object_alloc()
 * 
 * C-style memory allocation is through:
 *  vm_allocate()
 *  vm_reallocate()
 *  vm_free()
 * 
 * Various macros wrap those functions for convenience.
 * 
 * If you are implementing those functions or the gc, then heap_ can be used, with
 * due consideration for concurrent access.
 * 
 * The garbage collector is hooked into the standard allocation functions. In time, it will
 * also be designed to be O(1) in cases needed by the language, but this is not yet implemented.
 *
 * Obj instances are tracked in two places. All instances can be traversed, by the linked
 * list formed from the next member of Obj.
 *
 * If the Obj instance should not be deleted, it should be present in a global visible to markRoots()
 *
 * The globals are notably the language stack, some VM state.
 *
 * Since any call allocating memory can trigger the GC, objects constructed via multiple allocation calls
 * often need care in storage during this phase. Objects are set as owned as soon as possible after creation
 * to ensure that they are eligible for GC. Though this is only done once they are attaced to a global root.
 * Note that a partially constructed object must be safe to free, and object allocation zero's the whole
 * memory cell as a convenience for this
 *
 * An external heap implementation (../external/o1heap) is used to provide O(1) allocation,
 * but it can be switched out (see heap.h & .c), for example to use c stdlib based
 * memory debug and analysis tools.
 */

#include <stdbool.h>
#include <stddef.h>

#define ALLOCATE_OBJ(type, objectType) (type*)vm_object_alloc(sizeof (type), objectType)
#define vm_object_owned(OBJ) gc_own_object((OBJ)) // tell the GCr that the obj is now owned and is eligible for GC

typedef struct ObjString ObjString;
typedef struct Value Value;

typedef enum {
    OBJ_BOUND_METHOD,
    OBJ_CLASS,
    OBJ_CLOSURE,
    OBJ_FUNCTION,
    OBJ_INSTANCE,
    OBJ_NATIVE,
    OBJ_BUILTIN,
    OBJ_ROUTINE,
    OBJ_CHANNELCONTAINER,
    OBJ_STRING,
    OBJ_UPVALUE,
    OBJ_UNOWNED_PACKEDCONTAINER,
    OBJ_PACKEDCONTAINER,
    OBJ_PACKEDSTORAGE,
    OBJ_YARGTYPE,
    OBJ_YARGTYPE_ARRAY,
    OBJ_YARGTYPE_STRUCT,
    OBJ_YARGTYPE_POINTER,
    OBJ_YARGTYPE_MAP,
    OBJ_SYNCGROUP,
    OBJ_MAP,
    OBJ_STACKSLICE,
    OBJ_AST,
    OBJ_PLACEALIAS,
    OBJ_SCANNER,
    OBJ_PARSER,
    OBJ_STMT_EXPRESSION,
    OBJ_STMT_PRINT,
    OBJ_STMT_POKE,
    OBJ_STMT_ERROR,
    OBJ_STMT_VARDECLARATION,
    OBJ_STMT_FIELDDECLARATION,
    OBJ_STMT_PLACEDECLARATION,
    OBJ_STMT_BLOCK,
    OBJ_STMT_IF,
    OBJ_STMT_FUNDECLARATION,
    OBJ_STMT_WHILE,
    OBJ_STMT_RETURN,
    OBJ_STMT_YIELD,
    OBJ_STMT_FOR,
    OBJ_STMT_CLASSDECLARATION,
    OBJ_EXPR_VALUE_LITERAL,
    OBJ_EXPR_OPERATION,
    OBJ_EXPR_GROUPING,
    OBJ_EXPR_NAMEDVARIABLE,
    OBJ_EXPR_CALL,
    OBJ_EXPR_CALL_BUILTIN,
    OBJ_EXPR_COLLECTION_INITIALIZER,
    OBJ_EXPR_COLLECTION_ELEMENT,
    OBJ_EXPR_PAIR,
    OBJ_EXPR_BUILTIN,
    OBJ_EXPR_DOT,
    OBJ_EXPR_SUPER,
    OBJ_EXPR_TYPE,
    OBJ_EXPR_TYPE_STRUCT,
    OBJ_EXPR_TYPE_INDEXED_COLLECTION,
    OBJ_INT,
    OBJ_INVALID
} ObjType;

typedef struct Obj Obj;

typedef struct Obj {
    ObjType type;
    bool isMarked;
    bool isOwned;
    Obj* next;
} Obj;

Obj *vm_object_alloc(size_t size, ObjType type);                // create a local object, it won’t be GCd until vm_object_own() is called
void vm_object_alloc_owned(Obj **, size_t size, ObjType type);  // create an object owned by another GCd object, it will be GCd when the owner is GCd
void vm_value_owned(Value const *);                             // check if the value holds an object then tell the GCr that it and its type are now owned and are eligible for GC
void vm_object_unowned(Obj *);                                  // tell the GCr that the obj (e.g. interred string) is in use and ineligible for GC

ObjString* objectToString(const Obj* value);

#endif
