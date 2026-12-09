#include "vm.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#ifdef CYARG_PICO_SDK_TARGET
#include <pico/multicore.h>
#endif

#ifdef CYARG_FEATURE_TEST_SYSTEM
#include "test-system/testSystem.h"
#endif

#include "common.h"
#include "object_gc_impl.h"
#include "compiler.h"
#include "debug.h"
#include "object.h"
#include "yargtype.h"
#include "yargobject.h"
#include "vmobject.h"
#include "native.h"
#include "builtin.h"
#include "routine.h"
#include "channel.h"
#include "yargtype.h"
#include "xip_library.h"
#include "yargstructtype.h"
#include "packed_containers.h"
#include "keyvaluestore.h"

VM vm;

static void binaryIntOp(ObjRoutine* routine, char const *c);
static void binaryIntBoolOp(ObjRoutine* routine, char const *c);
static void unaryIntOp(ObjRoutine* routine, int op);

void vmPinnedRoutineHandler(size_t handler) {
    ObjRoutine* routine = vm.pinnedRoutines[handler];
    runAndRenter(routine);
}


void pinnedRoutine0(void) { vmPinnedRoutineHandler(0); }
void pinnedRoutine1(void) { vmPinnedRoutineHandler(1); }
void pinnedRoutine2(void) { vmPinnedRoutineHandler(2); }
void pinnedRoutine3(void) { vmPinnedRoutineHandler(3); }
void pinnedRoutine4(void) { vmPinnedRoutineHandler(4); }
void pinnedRoutine5(void) { vmPinnedRoutineHandler(5); }
void pinnedRoutine6(void) { vmPinnedRoutineHandler(6); }
void pinnedRoutine7(void) { vmPinnedRoutineHandler(7); }
void pinnedRoutine8(void) { vmPinnedRoutineHandler(8); }
void pinnedRoutine9(void) { vmPinnedRoutineHandler(9); }

bool installPinnedRoutine(ObjRoutine* pinnedRoutine, uintptr_t* address) {
    vm_mutex_enter_blocking(&vm.env);

    for (size_t i = 0; i < MAX_PINNED_ROUTINES; i++) {
        if (vm.pinnedRoutines[i] == NULL) {
            vm.pinnedRoutines[i] = pinnedRoutine;
            *address = (uintptr_t)vm.pinnedRoutineHandlers[i];
            vm_mutex_exit(&vm.env);
            return true;
        }
    }
    vm_mutex_exit(&vm.env);
    return false;
}

bool removePinnedRoutine(uintptr_t address) {
    vm_mutex_enter_blocking(&vm.env);
    for (size_t i = 0; i < MAX_PINNED_ROUTINES; i++) {
        if (vm.pinnedRoutineHandlers[i] == (PinnedRoutineHandler)address) {
            vm.pinnedRoutineHandlers[i] = NULL;
            vm_mutex_exit(&vm.env);
            return true;
        }
    }
    vm_mutex_exit(&vm.env);
    return false;
}

// cyarg: use ascii 'y' 'a' 'r' 'g'
#define FLAG_VALUE 0x79617267

void vmCore1Entry(void) {
#ifdef CYARG_PICO_SDK_TARGET
    multicore_fifo_push_blocking(FLAG_VALUE);
    uint32_t g = multicore_fifo_pop_blocking();

    if (g != FLAG_VALUE) {
        fatalVMError("Core1 entry and sync failed.");
    }
#endif

    ObjRoutine* core = vm.core1;
    runAndRenter(core);
    vm.core1 = NULL;
}

void runOnCore1(ObjRoutine* routine) {
#ifdef CYARG_PICO_SDK_TARGET
    vm.core1 = routine;

    routineSetStateRunning(vm.core1);
    multicore_reset_core1();
    multicore_launch_core1(vmCore1Entry);

    // Wait for it to start up
    uint32_t g = multicore_fifo_pop_blocking();
    if (g != FLAG_VALUE) {
        fatalVMError("Core1 startup failure.");
        return;
    }
    multicore_fifo_push_blocking(FLAG_VALUE);
#else
#endif
}

void fatalVMError(const char* format, ...) {
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);

    PRINTERR("fatal VM error\n");
    exit(5);
}

static void defineNative(ObjRoutine* context, const char* name, NativeFn function) {
    ObjString* nameString = copyString(name, (int)strlen(name));
    ObjNative* native = newNative(function);

    keyValueStoreSetValue(&vm.globals, nameString, &NATIVE_VAL(native));

    vm_object_owned(&native->obj);
    vm_object_owned(&nameString->obj);
}

static void defineGlobal(ObjRoutine* context, const char* name, Value value) {
    ObjString* nameString = copyString(name, (int)strlen(name));

    keyValueStoreSetValue(&vm.globals, nameString, &value);
    vm_object_owned(&nameString->obj);
}

void initVMMemory(void) {

    memset(&vm, 0, sizeof(VM));

    vm_mutex_init(&vm.env);
    vm_mutex_init(&vm.mem);
    vm_heap_init(&vm.mem);
    vm_objects_init(&vm.mem);
}

void initVMRuntime(void) {
    vm.pinnedRoutineHandlers[0] = pinnedRoutine0;
    vm.pinnedRoutineHandlers[1] = pinnedRoutine1;
    vm.pinnedRoutineHandlers[2] = pinnedRoutine2;
    vm.pinnedRoutineHandlers[3] = pinnedRoutine3;
    vm.pinnedRoutineHandlers[4] = pinnedRoutine4;
    vm.pinnedRoutineHandlers[5] = pinnedRoutine5;
    vm.pinnedRoutineHandlers[6] = pinnedRoutine6;
    vm.pinnedRoutineHandlers[7] = pinnedRoutine7;
    vm.pinnedRoutineHandlers[8] = pinnedRoutine8;
    vm.pinnedRoutineHandlers[9] = pinnedRoutine9;

    // Initialise the mutex for VM runtime env
    vm_mutex_init(&vm.env);

    // must be done before initRoutine()
    keyValueStoreInit(&vm.globals);
    stringStoreInit(&vm.stringStore);

    // We have two Obj here not on the heap. hack up their init.
    vm.core0.obj.type = OBJ_ROUTINE;
    initRoutine(&vm.core0);

    vm.bootFunction.obj.type = OBJ_FUNCTION;
    initFunction(&vm.bootFunction);

    vm.initString = copyString("init", 4);
    vm_object_owned(&vm.initString->obj);
    vm.thisString = copyString("this", 4);
    vm_object_owned(&vm.thisString->obj);
    vm.superString = copyString("super", 5);
    vm_object_owned(&vm.superString->obj);
    vm.emptyString = copyString("", 0);
    vm_object_owned(&vm.emptyString->obj);

    defineNative(&vm.core0, "clock", clockNative);
    defineNative(&vm.core0, "c_clock_get_hz", clock_get_hzNative);

    defineNative(&vm.core0, "irq_remove_handler", irq_remove_handlerNative);
    defineNative(&vm.core0, "irq_add_shared_handler", irq_add_shared_handlerNative);

    defineNative(&vm.core0, "c_stdin_gets", stdin_getsNative);
    defineNative(&vm.core0, "c_stdin_eof", stdin_eofNative);
    defineNative(&vm.core0, "c_stdout_puts", stdout_putsNative);
    defineNative(&vm.core0, "c_stderr_puts", stderr_putsNative);
    defineNative(&vm.core0, "c_stderr_put_newline", stderr_put_newlineNative);

    defineNative(&vm.core0, "c_readFileIntoBuffer", readFileIntoBufferNative);
    defineNative(&vm.core0, "c_fileSize", fileSizeNative);
    defineNative(&vm.core0, "c_fileExists", fileExistsNative);

#if defined(CYARG_FEATURE_HOSTED_REPL)
    defineNative(&vm.core0, "host_argc", host_argcNative);
    defineNative(&vm.core0, "host_argn", host_argnNative);
    defineNative(&vm.core0, "host_exitCode", host_exitCodeNative);
#endif

    uintptr_t vm_xip_start = (uintptr_t)xipLibHeader;
    defineGlobal(&vm.core0, "vm_xip_start", ADDRESS_VAL(vm_xip_start));

    defineNative(&vm.core0, "vm_xip_string_node", vm_xip_string_nodeNative);
}

void freeVM(void) {
    keyValueStoreFree(&vm.globals);
#if defined CYARG_ORDERED_STRING_TREE
    stringStoreInit(&vm.stringStore); // nothing allocated in the string store
#else
    freeTable(&vm.stringStore);
#endif
    freeRoutine(&vm.core0);
    freeFunction(&vm.bootFunction);
    vm.core1 = NULL;
    vm.initString = NULL;
    vm.thisString = NULL;
    vm.superString = NULL;
    vm.emptyString = NULL;
    vm.libraryPath = NULL;
#ifdef CYARG_FEATURE_TEST_SYSTEM
    ts_end_session();
#endif
    vm_objects_free();
}

void vmRemoveUnmarkedRoots() {
    stringStoreDeleteUnmarked(&vm.stringStore);
}

void markVMRoots(void) {

    // Don't use markObject, as these are not on the heap.
    markRoutine(&vm.core0);
    markFunction(&vm.bootFunction);
    
    markObject((Obj*)vm.core1);

    for (int i = 0; i < MAX_PINNED_ROUTINES; i++) {
        markObject((Obj*)vm.pinnedRoutines[i]);
    }

    // todo - replace with xip strings - they need not be GCd but still need to be in the string store
    markObject((Obj*)vm.initString);
    markObject((Obj*)vm.thisString);
    markObject((Obj*)vm.superString);
    markObject((Obj*)vm.emptyString);
    markObject((Obj*)vm.libraryPath);
    keyValueStoreMark(&vm.globals);
}

bool callfn(ObjRoutine* routine, ObjClosure* closure, int argCount) {
    if (argCount != closure->function->arity) {
        runtimeError(routine, "Expected %d arguments but got %d.",
                     closure->function->arity, argCount);
        return false;
    }

    if (routineStackOverflow(routine)) {
        return false;
    }

    routineNewFrame(routine, closure, argCount);
    return true;
}

static InterpretResult callValue(ObjRoutine* routine, Value callee, int argCount) {
    if (IS_BOUND_METHOD(callee)) {
        ObjBoundMethod* bound = AS_BOUND_METHOD(callee);
        ValueCell* target = peekCell(routine, argCount);
        target->value = bound->reciever;
        target->cellType = NULL;
        return callfn(routine, bound->method, argCount) ? INTERPRET_OK : INTERPRET_RUNTIME_ERROR;
    } else if (IS_CLASS(callee)) {
        ObjClass* klass = AS_CLASS(callee);
        ValueCell* target = peekCell(routine, argCount);
        target->value = INSTANCE_VAL(newInstance(klass));
        vm_value_owned(&target->value);
        target->cellType = NULL;
        Value initializer;
        if (keyValueStoreGetValue(&klass->methods, vm.initString, &initializer)) {
            return callfn(routine, AS_CLOSURE(initializer), argCount) ? INTERPRET_OK : INTERPRET_RUNTIME_ERROR;
        } else if (argCount != 0) {
            runtimeError(routine, "Expected 0 arguments but got %d.", argCount);
            return INTERPRET_RUNTIME_ERROR;
        }
        return INTERPRET_OK;
    } else if (IS_CLOSURE(callee)) {
        return callfn(routine, AS_CLOSURE(callee), argCount) ? INTERPRET_OK : INTERPRET_RUNTIME_ERROR;
    } else if (IS_NATIVE(callee)) {
        NativeFn native = AS_NATIVE(callee);
        if (native(routine, argCount)) {
            popNBehindTop(routine, argCount + 1);
            return INTERPRET_OK;
        } else {
            return INTERPRET_RUNTIME_ERROR;
        }
    } else if (IS_BUILTIN(callee)) {
        BuiltinFun builtin = AS_BUILTIN(callee);
        if (builtin(routine, argCount)) {
            popNBehindTop(routine, argCount);
            return INTERPRET_OK;
        } else {
            return INTERPRET_RUNTIME_ERROR;
        }
    }
    runtimeError(routine, "Can only call functions and classes.");
    return INTERPRET_RUNTIME_ERROR;
}

static InterpretResult invokeFromClass(ObjRoutine* routine, ObjClass* klass, ObjString* name,
                            int argCount) {
    Value method;
    if (!keyValueStoreGetValue(&klass->methods, name, &method)) {
        runtimeError(routine, "Undefined property '%s'.", name->chars);
        return INTERPRET_RUNTIME_ERROR;
    }
    return callfn(routine, AS_CLOSURE(method), argCount) ? INTERPRET_OK : INTERPRET_RUNTIME_ERROR;
}

static InterpretResult invoke(ObjRoutine* routine, ObjString* name, int argCount) {
    Value receiver = peek(routine, argCount);

    if (!IS_INSTANCE(receiver) && !IS_STRUCT(receiver)) {
        runtimeError(routine, "Only instances have methods.");
        return INTERPRET_RUNTIME_ERROR;
    }

    if (IS_INSTANCE(receiver)) {
        ObjInstance* instance = AS_INSTANCE(receiver);

        Value value;
        if (keyValueStoreGetValue(&instance->fields, name, &value)) {
            ValueCell* target = peekCell(routine, argCount);

            target->value = value;
            target->cellType = NULL;
            return callValue(routine, value, argCount);
        }

        return invokeFromClass(routine, instance->klass, name, argCount);
    } else {
        assert(IS_STRUCT(receiver));

        size_t index;
        const ObjConcreteYargTypeStruct* structType = (const ObjConcreteYargTypeStruct*)receiver.type;
        if (!structFieldIndex(structType, name, &index)) {
            runtimeError(routine, "field not present in struct.");
            return INTERPRET_RUNTIME_ERROR;
        }
        Value result = structField(receiver, index);
        if (!IS_CLOSURE(result)) {
            runtimeError(routine, "field value must be function.");
            vm_value_owned(&result);
            return INTERPRET_RUNTIME_ERROR;
        }

        InterpretResult r = callfn(routine, AS_CLOSURE(result), argCount) ? INTERPRET_OK : INTERPRET_RUNTIME_ERROR;
        vm_value_owned(&result);
        return r;
    }
}

static void bindMethod(ObjRoutine* routine, ObjClass* klass, ObjString* name) {
    Value method;
    if (!keyValueStoreGetValue(&klass->methods, name, &method)) {
        runtimeError(routine, "Undefined property '%s'.", name->chars);
        return;
    }

    ObjBoundMethod* bound = newBoundMethod(peek(routine, 0), AS_CLOSURE(method));
    pop1(routine);
    push(routine, BOUNDMETHOD_VAL(bound));
    vm_object_owned(&bound->obj);
}

static void defineMethod(ObjRoutine* routine, ObjString* name) {
    Value method = peek(routine, 0);
    ObjClass* klass = AS_CLASS(peek(routine, 1));
    keyValueStoreSetValue(&klass->methods, name, &method);
    pop1(routine);
}

static bool derefArrayElement(ObjRoutine* routine) {
    TR_ENTRY;
    if (!is_positive_integer(peek(routine, 0))) {
        runtimeError(routine, "Expected an array and a positive or unsigned integer.");
        TR_EXIT(0);
        return false;
    }
    size_t index = as_positive_integer(peek(routine, 0));
    Value result = NIL_VAL;

    if (IS_UNIFORMARRAY(peek(routine, 1))) {
        Value arrayVal = peek(routine, 1);
        const ObjConcreteYargTypeArray* arrayType = (const ObjConcreteYargTypeArray*)arrayVal.type;
        if (index >= arrayType->cardinality) {
            runtimeError(routine, "Array index %zu out of bounds.", index);
            TR_EXIT(0);
            return false;
        }
        result = arrayElement(peek(routine, 1), index);
    } else {
        Value arrayVal = pointerDestination(peek(routine, 1));
        const ObjConcreteYargTypeArray* arrayType = (const ObjConcreteYargTypeArray*)arrayVal.type;
        if (index >= arrayType->cardinality) {
            runtimeError(routine, "Array index %zu out of bounds.", index);
            vm_value_owned(&arrayVal);
            TR_EXIT(0);
            return false;
        }
        result = arrayElementPointer(arrayVal, index);
        vm_value_owned(&arrayVal);
    }

    popN(routine, 2);
    push(routine, result);
    vm_value_owned(&result);
    TR_EXIT(0);
    return true;
}

static bool derefMapElement(ObjRoutine* routine) {
    Value key = peek(routine, 0);
    Value mapVal = peek(routine, 1);
    if (!IS_STRING(key)) {
        runtimeError(routine, "Expected a string key.");
        return false;
    }
    ObjMap* map = AS_MAP(mapVal);
    Value result;
    if (!keyValueStoreGetValue(&map->entries, AS_STRING(key), &result)) {
        result = NIL_VAL;
    }
    popN(routine, 2);
    push(routine, result);
    return true;
}

static bool derefStructElement(ObjRoutine* routine) {
    Value indexVal = peek(routine, 0);
    Value container = peek(routine, 1);

    if (!is_positive_integer(indexVal)) {
        runtimeError(routine, "Expected a positive integer.");
        return false;
    }
    
    size_t index = as_positive_integer(indexVal);
    Value result = structField(container, index);

    popN(routine, 2);
    push(routine, result);
    vm_value_owned(&result);
    return true;
}

static void op_deref_element(ObjRoutine* routine) {

    Value collection = peek(routine, 1);

    if (IS_UNIFORMARRAY(collection) || isArrayPointer(collection)) {
        derefArrayElement(routine);
    } else if (IS_MAP(collection)) {
        derefMapElement(routine);
    } else if (IS_STRUCT(collection)) {
        derefStructElement(routine);
    } else {
        runtimeError(routine, "Expected a map, struct, or array as target.");
    }
}


static bool setAnArrayElement(ObjRoutine* routine, Value arrayVal, Value indexVal, Value rhs) {

    if (!is_positive_integer(indexVal)) {
        runtimeError(routine, "Expected an array and a positive or unsigned integer.");
        return false;
    }

    size_t index = as_positive_integer(indexVal);

    const ObjConcreteYargTypeArray* arrayType = (const ObjConcreteYargTypeArray*)arrayVal.type;

    if (index >= arrayType->cardinality) {
        runtimeError(routine, "Array index %zu out of bounds (0:%zu)", index, arrayType->cardinality - 1);
        return false;
    }

    if (!setArrayElement(arrayVal, index, rhs)) {
        runtimeError(routine, "Cannot set array element to incompatible type.");
        return false;
    }

    return true;
}

static bool setMapElement(ObjRoutine* routine, ObjMap* map, Value key, Value rhs) {
    if (!IS_STRING(key)) {
        runtimeError(routine, "Expected a string key for map assignment.");
        return false;
    }
    keyValueStoreSetValue(&map->entries, AS_STRING(key), &rhs);
    return true;
}

static void op_set_element(ObjRoutine* routine) {

    Value collection = peek(routine, 2);
    Value index = peek(routine, 1);
    Value rhs = peek(routine, 0);

    bool result = false;

    if (IS_MAP(collection)) {
        result = setMapElement(routine, AS_MAP(collection), index, rhs);
    } else if (IS_UNIFORMARRAY(collection)) {
        result = setAnArrayElement(routine, collection, index, rhs);
    } else if (IS_STRUCT(collection)) {
        runtimeError(routine, "Setting struct elements is not supported yet.");
    } else {
        runtimeError(routine, "Expected an array and a positive or unsigned integer.");
    }

    if (result) {
        popN(routine, 2);
    }
}

static void derefPtr(ObjRoutine* routine) {
    Value pointerVal = peek(routine, 0);

    Value target = pointerDestination(pointerVal);

    pop1(routine);
    push(routine, target);
    vm_value_owned(&target);
}

static bool isFalsey(Value value) {
    return IS_NIL(value) || (IS_BOOL(value) && !AS_BOOL(value));
}

static void concatenate(ObjRoutine* routine) {
    ObjString* b = AS_STRING(peek(routine, 0));
    ObjString* a = AS_STRING(peek(routine, 1));

    ObjString* result = concatenateStrings(a, b);
    popN(routine, 2);
    push(routine, STRING_VAL(result));
    vm_object_owned(&result->obj);
}

static void promote(Value *left, Value *right)
{
    assert(left != 0 && right != 0);

    Value *toPromote = 0, *promotionToTypeOf;
    if (IS_INT(*left) && (AS_INT(*left)->literal_))
    {
        toPromote = left;
        promotionToTypeOf = right;
    }
    else if (IS_INT(*right) && (AS_INT(*right)->literal_))
    {
        toPromote = right;
        promotionToTypeOf = left;
    }

    if (toPromote != 0)
    {
        const ObjConcreteYargType* promoteTo = promotionToTypeOf->type;
        Int *bigInt = AS_INT(*toPromote);

        if (typesEqual(promoteTo, &yargTypes.int8)
            && int_is_range(bigInt, INT8_MIN, INT8_MAX) == INT_WITHIN) 
        {
            toPromote->type = promoteTo;
            toPromote->as.i8 = (int8_t) int_to_i32(bigInt);
        } 
        else if (typesEqual(promoteTo, &yargTypes.uint8)
                  && int_is_range(bigInt, 0, UINT8_MAX) == INT_WITHIN)
        {
            toPromote->type = promoteTo;
            toPromote->as.ui8 = (uint8_t) int_to_u32(bigInt);
        } 
        else if (typesEqual(promoteTo, &yargTypes.uint16)
                  && int_is_range(bigInt, INT16_MIN, INT16_MAX) == INT_WITHIN)
        {
            toPromote->type = promoteTo;
            toPromote->as.i16 = (int16_t) int_to_i32(bigInt);
        } 
        else if (typesEqual(promoteTo, &yargTypes.uint16)
                    && int_is_range(bigInt, 0, UINT16_MAX) == INT_WITHIN)
        {
            toPromote->type = promoteTo;
            toPromote->as.ui16 = (uint16_t) int_to_u32(bigInt);
        }
        else if (typesEqual(promoteTo, &yargTypes.int32)
            && int_is_range(bigInt, INT32_MIN, INT32_MAX) == INT_WITHIN)
        {
            toPromote->type = promoteTo;
            toPromote->as.i32 = int_to_i32(bigInt);
        }
        else if (typesEqual(promoteTo, &yargTypes.uint32)
                && int_is_range(bigInt, 0, UINT32_MAX) == INT_WITHIN)
        {
            toPromote->type = promoteTo;
            toPromote->as.ui32 = int_to_u32(bigInt);
        }
        else if (typesEqual(promoteTo, &yargTypes.int64)
                && int_is_range(bigInt, INT64_MIN, INT64_MAX) == INT_WITHIN)
        {
            toPromote->type = promoteTo;
            toPromote->as.i64 = int_to_i64(bigInt);
        }
        else if (typesEqual(promoteTo, &yargTypes.uint64)
                && int_is_range(bigInt, 0, UINT64_MAX) == INT_WITHIN)
        {
            toPromote->type = promoteTo;
            toPromote->as.ui64 = int_to_u64(bigInt);
        }
    }
}

void runtimeBinaryOpTypeError(ObjRoutine* routine, const char* op, const char* message) {
    Value lhs = peek(routine, 1);
    Value rhs = peek(routine, 0);

    Value lhsType = concrete_typeof(lhs);
    Value rhsType = concrete_typeof(rhs);
    ObjString* lhsTypeName = valueToString(lhsType);
    ObjString* rhsTypeName = valueToString(rhsType);

    runtimeError(routine, "%s Operands %s %s must both be %s", op, lhsTypeName->chars, rhsTypeName->chars, message);
    vm_object_owned(&rhsTypeName->obj);
    vm_object_owned(&lhsTypeName->obj);
}

Value op_len(ObjRoutine* context) {
    Value arg = peek(context, 0);
    size_t length = 0;

    if (IS_STRING(arg)) {
        ObjString* string = AS_STRING(arg);
        length = string->length;
    } else if (IS_UNIFORMARRAY(arg)) {
        ObjConcreteYargTypeArray* arrayType = (ObjConcreteYargTypeArray*) arg.type;
        length = arrayType->cardinality;
    } else if (IS_MAP(arg)) {
        ObjMap* map = AS_MAP(arg);
        length = keyValueStoreCount(&map->entries);
    } else {
        runtimeError(context, "Expected a string, array or map.");
        return NIL_VAL;
    }
    
    size_t numDigits;
    if (length < UINT16_MAX) {
        numDigits = 1;
    } else if (length < UINT32_MAX) {
        numDigits = 2;
    } else {
        numDigits = sizeof(size_t) / sizeof(uint16_t);
    }
    
    Value result;
    allocateIntValueFromCuint64(&result, length);

    return result;
}

InterpretResult run(ObjRoutine* routine) {
    TR_ENTRY;
    CallFrame* frame = routineCurrentFrame(routine);
    routineSetStateRunning(routine);

#define READ_BYTE() (*frame->ip++)

#define READ_SHORT() \
    (frame->ip += 2, \
    (uint16_t)((frame->ip[-2] << 8) | frame->ip[-1]))

#define READ_CONSTANT() \
    (frame->closure->function->chunk.constants.values[READ_BYTE()])

#define READ_STRING() AS_STRING(READ_CONSTANT())
#define BINARY_OP(routine, op) \
    do { \
        promote(&peekCell(routine, 1)->value, &peekCell(routine, 0)->value); \
        if (IS_I32(peek(routine, 0)) && IS_I32(peek(routine, 1))) { \
            int32_t b = AS_I32(pop(routine)); \
            int32_t a = AS_I32(pop(routine)); \
            push(routine, I32_VAL(a op b)); \
        } else if (IS_UI32(peek(routine, 0)) && IS_UI32(peek(routine, 1))) { \
            uint32_t b = AS_UI32(pop(routine)); \
            uint32_t a = AS_UI32(pop(routine)); \
            push(routine, UI32_VAL(a op b)); \
        } else if (IS_I8(peek(routine, 0)) && IS_I8(peek(routine, 1))) { \
            int8_t b = AS_I8(pop(routine)); \
            int8_t a = AS_I8(pop(routine)); \
            push(routine, I8_VAL(a op b)); \
        } else if (IS_UI8(peek(routine, 0)) && IS_UI8(peek(routine, 1))) { \
            uint8_t b = AS_UI8(pop(routine)); \
            uint8_t a = AS_UI8(pop(routine)); \
            push(routine, UI8_VAL(a op b)); \
        } else if (IS_I16(peek(routine, 0)) && IS_I16(peek(routine, 1))) { \
            int16_t b = AS_I16(pop(routine)); \
            int16_t a = AS_I16(pop(routine)); \
            push(routine, I16_VAL(a op b)); \
        } else if (IS_UI16(peek(routine, 0)) && IS_UI16(peek(routine, 1))) { \
            uint16_t b = AS_UI16(pop(routine)); \
            uint16_t a = AS_UI16(pop(routine)); \
            push(routine, UI16_VAL(a op b)); \
        } else if (IS_UI64(peek(routine, 0)) && IS_UI64(peek(routine, 1))) { \
            int64_t b = AS_UI64(pop(routine)); \
            int64_t a = AS_UI64(pop(routine)); \
            push(routine, UI64_VAL(a op b)); \
        } else if (IS_I64(peek(routine, 0)) && IS_I64(peek(routine, 1))) { \
            int64_t b = AS_I64(pop(routine)); \
            int64_t a = AS_I64(pop(routine)); \
            push(routine, I64_VAL(a op b)); \
        } else if (IS_DOUBLE(peek(routine, 0)) && IS_DOUBLE(peek(routine, 1))) { \
            double b = AS_DOUBLE(pop(routine)); \
            double a = AS_DOUBLE(pop(routine)); \
            push(routine, DOUBLE_VAL(a op b)); \
        } else if (IS_INT(peek(routine, 0)) && IS_INT(peek(routine, 1))) { \
            binaryIntOp(routine, #op); \
        } else { \
            runtimeBinaryOpTypeError(routine, #op, "numbers, integers or unsigned integers."); \
            return INTERPRET_RUNTIME_ERROR; \
        } \
    } while (false)
#define BINARY_BOOLEAN_OP(routine, op) \
    do { \
        if (IS_I32(peek(routine, 0)) && IS_I32(peek(routine, 1))) { \
            int32_t b = AS_I32(pop(routine)); \
            int32_t a = AS_I32(pop(routine)); \
            push(routine, BOOL_VAL(a op b)); \
        } else if (IS_UI32(peek(routine, 0)) && IS_UI32(peek(routine, 1))) { \
            uint32_t b = AS_UI32(pop(routine)); \
            uint32_t a = AS_UI32(pop(routine)); \
            push(routine, BOOL_VAL(a op b)); \
        } else if (IS_I8(peek(routine, 0)) && IS_I8(peek(routine, 1))) { \
            int8_t b = AS_I8(pop(routine)); \
            int8_t a = AS_I8(pop(routine)); \
            push(routine, BOOL_VAL(a op b)); \
        } else if (IS_UI8(peek(routine, 0)) && IS_UI8(peek(routine, 1))) { \
            uint8_t b = AS_UI8(pop(routine)); \
            uint8_t a = AS_UI8(pop(routine)); \
            push(routine, BOOL_VAL(a op b)); \
        } else if (IS_I16(peek(routine, 0)) && IS_I16(peek(routine, 1))) { \
            int16_t b = AS_I16(pop(routine)); \
            int16_t a = AS_I16(pop(routine)); \
            push(routine, BOOL_VAL(a op b)); \
        } else if (IS_UI16(peek(routine, 0)) && IS_UI16(peek(routine, 1))) { \
            uint16_t b = AS_UI16(pop(routine)); \
            uint16_t a = AS_UI16(pop(routine)); \
            push(routine, BOOL_VAL(a op b)); \
        } else if (IS_UI64(peek(routine, 0)) && IS_UI64(peek(routine, 1))) { \
            uint64_t b = AS_UI64(pop(routine)); \
            uint64_t a = AS_UI64(pop(routine)); \
            push(routine, BOOL_VAL(a op b)); \
        } else if (IS_I64(peek(routine, 0)) && IS_I64(peek(routine, 1))) { \
            int64_t b = AS_I64(pop(routine)); \
            int64_t a = AS_I64(pop(routine)); \
            push(routine, BOOL_VAL(a op b)); \
        } else if (IS_DOUBLE(peek(routine, 0)) && IS_DOUBLE(peek(routine, 1))) { \
            double b = AS_DOUBLE(pop(routine)); \
            double a = AS_DOUBLE(pop(routine)); \
            push(routine, BOOL_VAL(a op b)); \
        } else if (IS_INT(peek(routine, 0)) && IS_INT(peek(routine, 1))) { \
            binaryIntBoolOp(routine, #op); \
        } else { \
            runtimeBinaryOpTypeError(routine, #op, "numbers, integers or unsigned integers."); \
            return INTERPRET_RUNTIME_ERROR; \
        } \
    } while (false)
#define BINARY_UINT_OP(routine, op) \
    do { \
        promote(&peekCell(routine, 1)->value, &peekCell(routine, 0)->value); \
        if (IS_UI32(peek(routine, 0)) && IS_UI32(peek(routine, 1))) { \
            uint32_t b = AS_UI32(pop(routine)); \
            uint32_t a = AS_UI32(pop(routine)); \
            uint32_t c = a op b; \
            push(routine, UI32_VAL(c)); \
        } else if (IS_UI8(peek(routine, 0)) && IS_UI8(peek(routine, 1))) { \
            uint8_t b = AS_UI8(pop(routine)); \
            uint8_t a = AS_UI8(pop(routine)); \
            uint8_t c = a op b; \
            push(routine, UI8_VAL(c)); \
        } else if (IS_UI16(peek(routine, 0)) && IS_UI16(peek(routine, 1))) { \
            uint16_t b = AS_UI16(pop(routine)); \
            uint16_t a = AS_UI16(pop(routine)); \
            uint16_t c = a op b; \
            push(routine, UI16_VAL(c)); \
        } else if (IS_UI64(peek(routine, 0)) && IS_UI64(peek(routine, 1))) { \
            uint64_t b = AS_UI64(pop(routine)); \
            uint64_t a = AS_UI64(pop(routine)); \
            uint64_t c = a op b; \
            push(routine, UI64_VAL(c)); \
        } else { \
            runtimeBinaryOpTypeError(routine, #op, "unsigned integers."); \
            return INTERPRET_RUNTIME_ERROR; \
        } \
    } while (false)

    for (;;) {
        if (routineErrorState(routine)) {
            TR_EXIT(0);
            return INTERPRET_RUNTIME_ERROR;
        }
        traceExecutionIfEnabled(routine);

        uint8_t instruction = READ_BYTE();
        static int ssi = 0;
        ssi++;
        switch (instruction) {
            case OP_CONSTANT: {
                Value constant = READ_CONSTANT();
                push(routine, constant);
                break;
            }
            case OP_IMMEDIATE_N8: case OP_IMMEDIATE_P8: case OP_IMMEDIATE_N16: case OP_IMMEDIATE_P16: case OP_IMMEDIATE_N24: case OP_IMMEDIATE_P24: {
                uint32_t num = READ_BYTE();
                if (instruction == OP_IMMEDIATE_N16 || instruction == OP_IMMEDIATE_P16 || instruction == OP_IMMEDIATE_N24 || instruction == OP_IMMEDIATE_P24)
                {
                    num += 256 * READ_BYTE();
                }
                if (instruction == OP_IMMEDIATE_N24 || instruction == OP_IMMEDIATE_P24)
                {
                    num += 65536 * READ_BYTE();
                }
                Value i = { .type = &yargTypes.integer };
                if (instruction == OP_IMMEDIATE_P8) {
                    (void) int_init_concrete2_u8(&i.as.bigSmallInt.i_, (uint8_t)num);
                } else {
                    (void) int_init_concrete2(&i.as.bigSmallInt.i_);
                    int_set_u(num, (Int *)&i.as.bigSmallInt.i_);
                    i.as.bigSmallInt.i_.neg_ = instruction == OP_IMMEDIATE_N8 || instruction == OP_IMMEDIATE_N16 || instruction == OP_IMMEDIATE_N24;
                }
                AS_BIG_SMALL_INT(i).literal_ = true;
                AS_INT(i)->literal_ = true;
                int_invariant(AS_INT(i));
                push(routine, i);
                break;
            }
            case OP_NIL: push(routine, NIL_VAL); break;
            case OP_TRUE: push(routine, BOOL_VAL(true)); break;
            case OP_FALSE: push(routine, BOOL_VAL(false)); break;
            case OP_POP: popN(routine, 1); break;
            case OP_GET_BUILTIN: {
                uint8_t builtin = READ_BYTE();
                BuiltinFun builtinFn = getBuiltinFunction(builtin);
                if (builtinFn == NULL) {
                    runtimeError(routine, "Undefined builtin function (OP_GET_BUILTIN) '%d'.", builtin);
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                ObjBuiltin* builtinObj = newBuiltin(builtinFn);
                push(routine, BUILTIN_VAL(builtinObj));
                vm_object_owned(&routine->obj);
                break;
            }
            case OP_SET_LOCAL: {
                uint8_t slot = READ_BYTE();
                ValueCell* rhs = peekCell(routine, 0);
                ValueCell* lhs = frameSlot(routine, frame, slot);
                ValueCellTarget lhsTrg = { .cellType = lhs->cellType, .value = &lhs->value };

                if (!assignToValueCellTarget(lhsTrg, rhs->value)) {
                    runtimeError(routine, "Cannot set local variable to incompatible type.");
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                break;
            }
            case OP_GET_LOCAL: {
                uint8_t slot = READ_BYTE();
                push(routine, frameSlot(routine, frame, slot)->value);
                break;
            }
            case OP_GET_GLOBAL: {
                vm_mutex_enter_blocking(&vm.env);
                ObjString* name = READ_STRING();
                ValueCell cell;
                if (!keyValueStoreGet(&vm.globals, name, &cell)) {
                    runtimeError(routine, "Undefined variable (OP_GET_GLOBAL) '%s'.", name->chars);
                    vm_mutex_exit(&vm.env);
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                push(routine, cell.value);
                vm_mutex_exit(&vm.env);
                break;
            }
            case OP_DEFINE_GLOBAL: {
                vm_mutex_enter_blocking(&vm.env);
                ObjString* name = READ_STRING();
                keyValueStoreSet(&vm.globals, name, peekCell(routine, 0));
                pop1(routine);
                vm_mutex_exit(&vm.env);
                break;
            }
            case OP_SET_GLOBAL: {
                vm_mutex_enter_blocking(&vm.env);
                ObjString* name = READ_STRING();
                ValueCell* lhs = NULL;
                if (keyValueStorePlace(&vm.globals, name, &lhs)) {
                    ValueCell* rhs = peekCell(routine, 0);
                    ValueCellTarget lhsTrg = { .cellType = lhs->cellType, .value = &lhs->value };

                    if (!assignToValueCellTarget(lhsTrg, rhs->value)) {
                        runtimeError(routine, "Cannot set global variable to incompatible type.");
                        vm_mutex_exit(&vm.env);
                        TR_EXIT(0);
                        return INTERPRET_RUNTIME_ERROR;
                    }
                } else {
                    runtimeError(routine, "Undefined variable (OP_SET_GLOBAL) '%s'.", name->chars);
                    vm_mutex_exit(&vm.env);
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                vm_mutex_exit(&vm.env);
                break;
            }
            case OP_INITIALISE: {
                Value targetType = peek(routine, 1);
                ValueCell* rhs = peekCell(routine, 0);
                Value result;
                if (!canInitialiseType(targetType, rhs->value, &result)) {
                    runtimeError(routine, "Cannot initialise variable with this value.");
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                popN(routine, 2);
                pushTyped(routine, result, targetType);
                break;
            }
            case OP_INITIALISE_DEFAULT: {
                Value targetType = peek(routine, 0);
                Value result = defaultValue(targetType);
                pop1(routine);
                pushTyped(routine, result, targetType);
                vm_value_owned(&result);
                break;
            }
            case OP_VALUE_BY_VALUE: {
                Value rhs = peek(routine, 0);
                Value lhs = duplicateValue(rhs);
                pop1(routine);
                push(routine, lhs);
                vm_value_owned(&lhs);
                break;
            }
            case OP_GET_UPVALUE: {
                uint8_t slot = READ_BYTE();
                push(routine, frame->closure->upvalues[slot]->contents->value);
                break;
            }
            case OP_SET_UPVALUE: {
                uint8_t slot = READ_BYTE();
                ValueCell* rhs = peekCell(routine, 0);
                ValueCellTarget lhsTrg = { 
                    .cellType = frame->closure->upvalues[slot]->contents->cellType, 
                    .value = &frame->closure->upvalues[slot]->contents->value 
                };

                if (!assignToValueCellTarget(lhsTrg, rhs->value)) {
                    runtimeError(routine, "Cannot set local variable to incompatible type.");
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                break;
            }
            case OP_GET_PROPERTY: {
                if (!IS_INSTANCE(peek(routine, 0)) && !IS_STRUCT(peek(routine, 0)) && !isStructPointer(peek(routine, 0)) && !IS_INT(peek(routine, 0))) {
                    // int is a very special case, so we'll document the general case for ease of understanding.
                    runtimeError(routine, "Only instances, structs, pointers to structs have properties.");
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                if (IS_INSTANCE(peek(routine, 0))) {
                    ObjInstance* instance = AS_INSTANCE(peek(routine, 0));
                    ObjString* name = READ_STRING();

                    Value value;
                    if (keyValueStoreGetValue(&instance->fields, name, &value)) {
                        pop1(routine); // Instance
                        push(routine, value);
                        break;
                    }

                    bindMethod(routine, instance->klass, name);
                } else if (IS_STRUCT(peek(routine, 0))) {
                    Value structVal = peek(routine, 0);
                    ObjString* name = READ_STRING();
                    size_t index;
                    const ObjConcreteYargTypeStruct* structType = (const ObjConcreteYargTypeStruct*)structVal.type;
                    if (!structFieldIndex(structType, name, &index)) {
                        runtimeError(routine, "field not present in struct.");
                        TR_EXIT(0);
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    Value result = structField(structVal, index);
                    pop1(routine);
                    push(routine, result);
                    vm_value_owned(&result);
                } else if (isStructPointer(peek(routine, 0))) {
                    Value pointerVal = peek(routine, 0);
                    ObjString* name = READ_STRING();

                    Value structVal = pointerDestination(pointerVal);
                    size_t index;
                    if (!structFieldIndex((const ObjConcreteYargTypeStruct*)structVal.type, name, &index)) {
                        runtimeError(routine, "field not present in struct.");
                        TR_EXIT(0);
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    Value result = structFieldPointer(structVal, index);
                    vm_value_owned(&structVal);

                    pop1(routine);
                    push(routine, result);
                    vm_value_owned(&result);

                    vm_object_owned(vm_object_alloc(sizeof (Obj), OBJ_INVALID)); // force GC
                    result.as.obj=result.as.obj;
                    structVal=structVal;

                } else if (IS_INT(peek(routine, 0))) {
                    Value i = pop(routine);
                    Int *b = AS_INT(i);
                    ObjString* name = READ_STRING();
                    if (strcmp(name->chars, "overflow") == 0)
                    {
                        push(routine, BOOL_VAL(b->overflow_));
                    }
                    else
                    {
                        runtimeError(routine, "Undefined property '%s' on int. Only 'overflow' is available.", name->chars);
                        TR_EXIT(0);
                        return INTERPRET_RUNTIME_ERROR;
                    }
                }
                break;
            }
            case OP_SET_PROPERTY: {
                if (!IS_INSTANCE(peek(routine, 1)) && !IS_STRUCT(peek(routine, 1))) {
                    runtimeError(routine, "Only instances and structs have fields.");
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                if (IS_INSTANCE(peek(routine, 1))) {
                    ObjInstance* instance = AS_INSTANCE(peek(routine, 1));
                    Value v = peek(routine, 0);
                    keyValueStoreSetValue(&instance->fields, READ_STRING(), &v);
                    Value value = pop(routine);
                    pop1(routine);
                    push(routine, value);
                } else if (IS_STRUCT(peek(routine, 1))) {
                    Value structVal = peek(routine, 1);
                    ObjString* name = READ_STRING();
                    size_t index;
                    if (!structFieldIndex((const ObjConcreteYargTypeStruct*)structVal.type, name, &index)) {
                        runtimeError(routine, "field not present in struct.");
                        TR_EXIT(0);
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    if (!setStructField(structVal, index, peek(routine, 0))) {
                        runtimeError(routine, "cannot assign to field type.");
                        TR_EXIT(0);
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    Value result = pop(routine);                 
                    pop1(routine);
                    push(routine, result);
                }
                break;
            }
            case OP_GET_SUPER: {
                ObjString* name = READ_STRING();
                ObjClass* superclass = AS_CLASS(pop(routine));

                bindMethod(routine, superclass, name);
                break;
            }
            case OP_EQUAL: case OP_GREATER: case OP_LESS: {
                if (IS_INT(peek(routine, 0)) && IS_INT(peek(routine, 1))) {
                    switch (instruction) {
                    case OP_EQUAL:
                        binaryIntBoolOp(routine, "==");
                        break;
                    case OP_GREATER:
                        binaryIntBoolOp(routine, ">");
                        break;
                    case OP_LESS:
                        binaryIntBoolOp(routine, "<");
                        break;
                    }
                } else {
                    promote(&peekCell(routine, 1)->value, &peekCell(routine, 0)->value);

                    switch (instruction) {
                    case OP_EQUAL: {
                        Value b = pop(routine);
                        Value a = pop(routine);
                        push(routine, BOOL_VAL(valuesEqual(a, b)));
                        break;
                    }
                    case OP_GREATER:
                        BINARY_BOOLEAN_OP(routine, >);
                        break;
                    case OP_LESS:
                        BINARY_BOOLEAN_OP(routine, <);
                        break;
                    }
                }
                break;
            }
            case OP_LEFT_SHIFT:  BINARY_UINT_OP(routine, <<); break;
            case OP_RIGHT_SHIFT: BINARY_UINT_OP(routine, >>); break;
            case OP_BITOR:       BINARY_UINT_OP(routine, |); break;
            case OP_BITAND:      BINARY_UINT_OP(routine, &); break;
            case OP_BITXOR:      BINARY_UINT_OP(routine, ^); break;
            case OP_ADD: {
                promote(&peekCell(routine, 1)->value, &peekCell(routine, 0)->value);

                if (IS_I32(peek(routine, 0)) && IS_I32(peek(routine, 1))) {
                    int32_t b = AS_I32(pop(routine));
                    int32_t a = AS_I32(pop(routine));
                    push(routine, I32_VAL(a + b));
                } else if (IS_UI32(peek(routine, 0)) && IS_UI32(peek(routine, 1))) {
                    uint32_t b = AS_UI32(pop(routine));
                    uint32_t a = AS_UI32(pop(routine));
                    push(routine, UI32_VAL(a + b));
                } else if (IS_I8(peek(routine, 0)) && IS_I8(peek(routine, 1))) {
                    int8_t b = AS_I8(pop(routine));
                    int8_t a = AS_I8(pop(routine));
                    push(routine, I8_VAL(a + b));
                } else if (IS_UI8(peek(routine, 0)) && IS_UI8(peek(routine, 1))) {
                    uint8_t b = AS_UI8(pop(routine));
                    uint8_t a = AS_UI8(pop(routine));
                    push(routine, UI8_VAL(a + b));
                } else if (IS_I16(peek(routine, 0)) && IS_I16(peek(routine, 1))) {
                    int16_t b = AS_I16(pop(routine));
                    int16_t a = AS_I16(pop(routine));
                    push(routine, I16_VAL(a + b));
                } else if (IS_UI16(peek(routine, 0)) && IS_UI16(peek(routine, 1))) {
                    uint16_t b = AS_UI16(pop(routine));
                    uint16_t a = AS_UI16(pop(routine));
                    push(routine, UI16_VAL(a + b));
                } else if (IS_I64(peek(routine, 0)) && IS_I64(peek(routine, 1))) {
                    int64_t b = AS_I64(pop(routine));
                    int64_t a = AS_I64(pop(routine));
                    push(routine, I64_VAL(a + b));
                } else if (IS_UI64(peek(routine, 0)) && IS_UI64(peek(routine, 1))) {
                    uint64_t b = AS_UI64(pop(routine));
                    uint64_t a = AS_UI64(pop(routine));
                    push(routine, UI64_VAL(a + b));
                } else if (IS_DOUBLE(peek(routine, 0)) && IS_DOUBLE(peek(routine, 1))) {
                    double b = AS_DOUBLE(pop(routine));
                    double a = AS_DOUBLE(pop(routine));
                    push(routine, DOUBLE_VAL(a + b));
                } else if (IS_ADDRESS(peek(routine, 1)) && IS_I32(peek(routine, 0))) {
                    int32_t b = AS_I32(pop(routine));
                    uintptr_t a = AS_ADDRESS(pop(routine));
                    push(routine, ADDRESS_VAL(a + b));
                } else if (IS_ADDRESS(peek(routine, 1)) && IS_UI32(peek(routine, 0))) {
                    uint32_t b = AS_UI32(pop(routine));
                    uintptr_t a = AS_ADDRESS(pop(routine));
                    push(routine, ADDRESS_VAL(a + b));
                } else if (IS_POINTER(peek(routine, 1)) && is_positive_integer(peek(routine, 0))) {
                    Value offset = pop(routine);
                    Value pointer = pop(routine);
                    offsetPointerDestination(pointer, offset);
                    push(routine, pointer);
                } else if (IS_STRING(peek(routine, 0)) && IS_STRING(peek(routine, 1))) {
                    concatenate(routine);
                } else if (IS_INT(peek(routine, 0)) && IS_INT(peek(routine, 1))) {
                    binaryIntOp(routine, "+");
                } else {
                    runtimeError(routine, "Operands must be two numbers or two strings.");
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                break;
            }
            case OP_MODULO: {
                promote(&peekCell(routine, 1)->value, &peekCell(routine, 0)->value);

                if (IS_I32(peek(routine, 0)) && IS_I32(peek(routine, 1))) {
                    int32_t b = AS_I32(pop(routine));
                    int32_t a = AS_I32(pop(routine));
                    int32_t r = a % b;
                    if ((a < 0 && b > 0) || (a > 0  && b < 0)) {
                        r += b;
                    }
                    push(routine, I32_VAL(r));
                } else if (IS_I8(peek(routine, 0)) && IS_I8(peek(routine, 1))) {
                    int8_t b = AS_I8(pop(routine));
                    int8_t a = AS_I8(pop(routine));
                    int8_t r = a % b;
                    if ((a < 0 && b > 0) || (a > 0  && b < 0)) {
                        r += b;
                    }
                    push(routine, I8_VAL(r));
                } else if (IS_I16(peek(routine, 0)) && IS_I16(peek(routine, 1))) {
                    int16_t b = AS_I16(pop(routine));
                    int16_t a = AS_I16(pop(routine));
                    int16_t r = a % b;
                    if ((a < 0 && b > 0) || (a > 0  && b < 0)) {
                        r += b;
                    }
                    push(routine, I16_VAL(r));
                } else if (IS_I64(peek(routine, 0)) && IS_I64(peek(routine, 1))) {
                    int64_t b = AS_I64(pop(routine));
                    int64_t a = AS_I64(pop(routine));
                    int64_t r = a % b;
                    if ((a < 0 && b > 0) || (a > 0  && b < 0)) {
                        r += b;
                    }
                    push(routine, I64_VAL(r));
                } else if (IS_UI32(peek(routine, 0)) && IS_UI32(peek(routine, 1))) {
                    uint32_t b = AS_UI32(pop(routine));
                    uint32_t a = AS_UI32(pop(routine));
                    push(routine, UI32_VAL(a % b));
                } else if (IS_UI8(peek(routine, 0)) && IS_UI8(peek(routine, 1))) {
                    uint8_t b = AS_UI8(pop(routine));
                    uint8_t a = AS_UI8(pop(routine));
                    push(routine, UI8_VAL(a % b));
                } else if (IS_UI16(peek(routine, 0)) && IS_UI16(peek(routine, 1))) {
                    uint16_t b = AS_UI16(pop(routine));
                    uint16_t a = AS_UI16(pop(routine));
                    push(routine, UI16_VAL(a % b));
                } else if (IS_UI64(peek(routine, 0)) && IS_UI64(peek(routine, 1))) {
                    uint64_t b = AS_UI64(pop(routine));
                    uint64_t a = AS_UI64(pop(routine));
                    push(routine, UI64_VAL(a % b));
                } else if (IS_INT(peek(routine, 0)) && IS_INT(peek(routine, 1))) {
                    binaryIntOp(routine, "%");
                } else {
                    runtimeError(routine, "Operands must integers or unsigned integers of same type.");
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                break;
            }
            case OP_SUBTRACT: BINARY_OP(routine, -); break;
            case OP_MULTIPLY: BINARY_OP(routine, *); break;
            case OP_DIVIDE: BINARY_OP(routine, /); break;
            case OP_NOT:
                push(routine, BOOL_VAL(isFalsey(pop(routine))));
                break;
            case OP_NEGATE: {
                if (IS_DOUBLE(peek(routine, 0))) {
                    push(routine, DOUBLE_VAL(-AS_DOUBLE(pop(routine))));
                } else if (IS_I32(peek(routine, 0))) {
                    push(routine, I32_VAL(-AS_I32(pop(routine))));
                } else if (IS_I8(peek(routine, 0))) {
                    push(routine, I8_VAL(-AS_I8(pop(routine))));
                } else if (IS_I16(peek(routine, 0))) {
                    push(routine, I16_VAL(-AS_I16(pop(routine))));
                } else if (IS_I64(peek(routine, 0))) {
                    push(routine, I64_VAL(-AS_I64(pop(routine))));
                } else if (IS_INT(peek(routine, 0))) {
                    unaryIntOp(routine, OP_NEGATE);
                } else {
                    runtimeError(routine, "Operand must be a number or integer.");
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                break;
            }
            case OP_ERROR: {
                Value errorValue = pop(routine);
                if (IS_NIL(errorValue)) {
                    runtimeError(routine, "Error: a non-nil value is required for error.");
                } else if (IS_UNIFORMARRAY(errorValue)) {
                    // for now special case an array of errors
                    resetRoutine(routine, errorValue);
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                } else {
                    ObjString *s = valueToString(errorValue);
                    runtimeError(routine, "Error: %s", s->chars);
                    vm_object_owned(&s->obj);
                }
                TR_EXIT(0);
                return INTERPRET_RUNTIME_ERROR;
            }
            case OP_PRINT: {
                ObjString* string = valueToString(peek(routine, 0));
                printf("%s\n", string->chars);
                vm_object_owned(&string->obj);
                pop1(routine);
                break;
            }
            case OP_POKE: {
                Value location = peek(routine, 0);
                Value assignment = peek(routine, 1);
                if (!(isAddressValue(location) || isUint32Pointer(location))) {
                    runtimeError(routine, "Location must be a pointer to an uint32 or address.");
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                if (!(is_positive_integer(assignment) || isAddressValue(assignment))) {
                    runtimeError(routine, "Value must be a positive integer or an address.");
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }

                uintptr_t nominal_address = 0;
                if (isUint32Pointer(location)) {
                    ObjPackedContainer* container = AS_PACKEDCONTAINER(location);
                    nominal_address = (uintptr_t) container->loc;
                }
                else if (IS_ADDRESS(location))
                {
                    nominal_address = AS_ADDRESS(location);
                }
                else
                {
                    nominal_address = int_to_u64(AS_INT(location));
                }
#if defined (CYARG_SELF_HOSTED)
                volatile uint32_t* reg = (volatile uint32_t*) nominal_address;
#endif

                size_t val;
                if (IS_ADDRESS(assignment)) {
                    val = AS_ADDRESS(assignment);
                } else {
                    val = as_positive_integer(assignment);
                }

#if defined (CYARG_SELF_HOSTED)
                *reg = val;
#elif defined(CYARG_OS_HOSTED)
#if defined(CYARG_FEATURE_TEST_SYSTEM)
                tsWrite(nominal_address, val);
#endif
                printf("poke 0x%08lx, 0x%08zx\n", nominal_address, val);
#endif
                popN(routine, 2);
                break;
            }
            case OP_JUMP: {
                uint16_t offset = READ_SHORT();
                frame->ip += offset;
                break;
            }
            case OP_JUMP_IF_FALSE: {
                uint16_t offset = READ_SHORT();
                if (isFalsey(peek(routine, 0))) frame->ip += offset;
                break;
            }
            case OP_LOOP: {
                uint16_t offset = READ_SHORT();
                frame->ip -= offset;
                break;
            }
            case OP_LEN: {
                Value result = op_len(routine);
                if (IS_NIL(result)) {
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                pop1(routine);
                push(routine, result);
                vm_value_owned(&result);
                break;
            }
            case OP_CALL_BUILTIN: {
                int builtin = READ_BYTE();
                int argCount = READ_BYTE();
                BuiltinFun builtinFn = getBuiltinFunction(builtin);
                if (builtinFn == NULL) {
                    runtimeError(routine, "Undefined builtin function (OP_CALL_BUILTIN) '%d'.", builtin);
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                if (builtinFn(routine, argCount)) {
                    popNBehindTop(routine, argCount);
                } else {
                    popN(routine, argCount);
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                break;
            }
            case OP_CALL: {
                int argCount = READ_BYTE();
                Value closure = peek(routine, argCount);
                InterpretResult result = callValue(routine, closure, argCount);
                if (result != INTERPRET_OK) {
                    TR_EXIT(0);
                    return result;
                }
                frame = routineCurrentFrame(routine);
                break;
            }
            case OP_INVOKE: {
                ObjString* method = READ_STRING();
                int argCount = READ_BYTE();
                InterpretResult result = invoke(routine, method, argCount);
                if (result != INTERPRET_OK) {
                    TR_EXIT(0);
                    return result;
                }
                frame = routineCurrentFrame(routine);
                break;
            }
            case OP_SUPER_INVOKE: {
                ObjString* method = READ_STRING();
                int argCount = READ_BYTE();
                ObjClass* superclass = AS_CLASS(pop(routine));
                InterpretResult result = invokeFromClass(routine, superclass, method, argCount);
                if (result != INTERPRET_OK) {
                    TR_EXIT(0);
                    return result;
                }
                frame = routineCurrentFrame(routine);
                break;
            }
            case OP_CLOSURE: {
                ObjFunction* function = AS_FUNCTION(READ_CONSTANT());
                ObjClosure* closure = newClosure(function);
                for (int i = 0; i < closure->cUpvalueCount; i++) {
                    uint8_t isLocal = READ_BYTE();
                    uint8_t index = READ_BYTE();
                    routineCaptureUpvalue(routine, closure, i, isLocal, frame, index);
                }
                push(routine, CLOSURE_VAL(closure));
                vm_object_owned(&closure->obj);
                break;
            }
            case OP_CLOSE_UPVALUE: op_close_upvalues(routine); break;
            case OP_YIELD: {
                if (routine == &vm.core0) {
                    runtimeError(routine, "Cannot yield from initial routine.");
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                yieldFromRoutine(routine);
                TR_EXIT(0);
                return INTERPRET_OK;
            }
            case OP_RETURN: {
                int remainingFrames = op_return(routine, frame);
                if (remainingFrames == 0) {
                    TR_EXIT(0);
                    return INTERPRET_OK;
                }
                frame = routineCurrentFrame(routine);
                break;
            }
            case OP_CLASS: {
                ObjClass *c = newClass(READ_STRING());
                push(routine, CLASS_VAL(c));
                vm_object_owned(&c->obj);
                break;
            }
            case OP_INHERIT: {
                Value superclass = peek(routine, 1);
                if (!IS_CLASS(superclass)) {
                    runtimeError(routine, "Superclass must be a class.");
                    TR_EXIT(0);
                   return INTERPRET_RUNTIME_ERROR;
                }

                ObjClass* subclass = AS_CLASS(peek(routine, 0));
                keyValueStoreAddAll(&AS_CLASS(superclass)->methods, &subclass->methods);
                pop1(routine); // Subclass.
                break;
            }
            case OP_METHOD:
                defineMethod(routine, READ_STRING());
                break;
            case OP_ELEMENT: op_deref_element(routine); break;
            case OP_SET_ELEMENT: op_set_element(routine); break;
            case OP_TYPE_LITERAL: {
                uint8_t typeCode = READ_BYTE();
                const ObjConcreteYargType* typeObj = newYargTypeFromTypeCode(typeCode);
                if (typeObj == NULL) {
                    runtimeError(routine, "Unknown type literal.");
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                push(routine, YARGTYPE_VAL(typeObj));
                break;
            }
            case OP_TYPE_STRUCT: {
                uint8_t fieldCount = READ_BYTE();
                ObjConcreteYargTypeStruct* st = (ObjConcreteYargTypeStruct*) newYargStructType(fieldCount);
                for (uint8_t i = 0; i < fieldCount; i++) {
                    // field type can be nil (any) or a concrete Yarg type
                    Value fieldTypeVal = peek(routine, 2);
                    ObjConcreteYargType* fieldType = NULL;
                    if (IS_YARGTYPE(fieldTypeVal)) {
                        fieldType = AS_YARGTYPE(fieldTypeVal);
                    }

                    ObjString* fieldName = AS_STRING(peek(routine, 0));
                    size_t existing_index = 0;
                    bool fieldExists = structFieldIndex(st, fieldName, &existing_index);
                    if (fieldExists) {
                        runtimeError(routine, "Field already exists in struct.");
                        vm_object_owned(&st->core.obj);
                        TR_EXIT(0);
                        return INTERPRET_RUNTIME_ERROR;
                    }

                    // offset value can be nil (auto) or a positive integer
                    Value offsetValue = peek(routine, 1);
                    if (IS_NIL(offsetValue)) {
                        appendFieldType(st, fieldType, fieldName);
                    } else if (is_positive_integer(offsetValue)) {
                        size_t offset = as_positive_integer(offsetValue);
                        appendFieldTypeAtOffset(st, fieldType, offset, fieldName);
                    }
                    popN(routine, 3);
                }
                push(routine, YARGTYPE_VAL(st));
                vm_object_owned(&st->core.obj);
                break;
            }
            case OP_TYPE_INDEXED_COLLECTION: {
                Value indexer = peek(routine, 0);

                ObjConcreteYargType* typeObject = NULL;

                if (IS_NIL(indexer) || IS_YARGTYPE(indexer)) {
                    ObjConcreteYargTypeMap* mapType = ALLOCATE_OBJ(ObjConcreteYargTypeMap, OBJ_YARGTYPE_MAP);
                    mapType->core.yt = TypeMap;
                    mapType->key_type = IS_NIL(indexer) ? NULL : AS_YARGTYPE(indexer);
                    mapType->value_type = IS_NIL(peek(routine, 1)) ? NULL : AS_YARGTYPE(peek(routine, 1));
                    if (!isSupportedMapKeyType((ObjConcreteYargType*) mapType)) {
                        runtimeError(routine, "Unsupported map key type.");
                        vm_object_owned(&mapType->core.obj);
                        TR_EXIT(0);
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    typeObject = &mapType->core;
                } else if (is_positive_integer(indexer)) {
                    size_t cardinality = as_positive_integer(indexer);
                    if (cardinality == 0) {
                        runtimeError(routine, "Array cardinality must be non zero.");
                        TR_EXIT(0);
                        return INTERPRET_RUNTIME_ERROR;
                    }
                    ObjConcreteYargType* elementType = AS_YARGTYPE(peek(routine, 1));
                    ObjConcreteYargTypeArray* array = (ObjConcreteYargTypeArray*) newYargArrayTypeFromType(elementType, cardinality);
                    typeObject = &array->core;
                } else {
                    runtimeError(routine, "Collection must be array or map.");
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }

                popN(routine, 2);
                push(routine, YARGTYPE_VAL(typeObject));
                vm_object_owned(&typeObject->obj);
                break;
            }
            case OP_DEREF_PTR: {
                derefPtr(routine);
                break;
            }
            case OP_SET_PTR_TARGET: {
                Value rhs = peek(routine, 0);
                Value lhs = peek(routine, 1);

                if (setPointerDestination(lhs, rhs)) {
                    popN(routine, 2);
                    push(routine, rhs);
                } else {
                    runtimeError(routine, "Cannot set pointer target to incompatible type.");
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                break;
            }
            case OP_PLACE: {
                Value location = peek(routine, 0);
                Value type = peek(routine, 1);
                if (!is_placeable_type(AS_YARGTYPE(type))) {
                    runtimeError(routine, "Cannot place this type.");
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                if (!IS_ADDRESS(location)) {
                    runtimeError(routine, "Value must be an address");
                    TR_EXIT(0);
                    return INTERPRET_RUNTIME_ERROR;
                }
                uintptr_t address = AS_ADDRESS(location);
                const ObjConcreteYargType* pointerType = newYargPointerType(AS_YARGTYPE(type));
                push(routine, YARGTYPE_VAL(pointerType));
                vm_object_owned(&pointerType->obj);
                Value result = createPackedValueContainerAt((void*)address, pointerType);

                popN(routine, 3);
                push(routine, result);
                vm_value_owned(&result);
                break;
            }
        }
        TR_EXIT(0);
    }
    TR_EXIT(0);

#undef READ_BYTE
#undef READ_SHORT
#undef READ_CONSTANT
#undef READ_STRING
#undef BINARY_BOOLEAN_OP
#undef BINARY_OP
}

typedef void (*bindBootstrapFunction)(ObjString* script);

static void bindBootstrapCode(const char* name, size_t nameLength, const uint8_t code[], size_t codeLength) {
    vm.bootFunction.fName = copyString(name, (int)nameLength);
    vm_object_owned(&vm.bootFunction.fName->obj);

    for (size_t i = 0; i < codeLength; i++) {
        writeChunk(&vm.bootFunction.chunk, code[i], 0);
    }
}

static void bindBootstrapScript(const char* name, size_t nameLength, const uint8_t code[], size_t codeLength,
                                ObjString* script, size_t constantIndex) {
    bindBootstrapCode(name, nameLength, code, codeLength);
    uint8_t constant = addConstant(&vm.bootFunction.chunk, STRING_VAL(script));
    assert(constant == vm.bootFunction.chunk.code[constantIndex]);
}

// note that it is assumed that the initial script is well-formed and won't
// produce a compile error. (use --compile to check this when editing the script)
uint8_t bootstrap[] = {
    OP_CONSTANT, 0,
    OP_CALL_BUILTIN, BUILTIN_READ_YARG_SOURCE, 1,
    OP_CALL_BUILTIN, BUILTIN_LOAD, 1,
    OP_IMMEDIATE_P8, 1,
    OP_ELEMENT,
    OP_CALL, 0,
    OP_RETURN
};

size_t bootstrap_parameter_offset = 1;

uint8_t compile_bootstrap[] = {
    OP_CONSTANT, 0,
    OP_CALL_BUILTIN, BUILTIN_READ_YARG_SOURCE, 1,
    OP_CALL_BUILTIN, BUILTIN_COMPILE, 1,
    OP_RETURN
};

size_t compile_bootstrap_parameter_offset = 1;

uint8_t xip_bootstrap[] = {
    OP_IMMEDIATE_P8, 1,
    OP_IMMEDIATE_P8, 1,
    OP_CALL_BUILTIN, BUILTIN_READ_XIP_FILE, 2,
    OP_CALL_BUILTIN, BUILTIN_LOAD, 1,
    OP_IMMEDIATE_P8, 1,
    OP_ELEMENT,
    OP_CALL, 0,
    OP_RETURN
};

InterpretResult bootstrapVM(Value* bootstrapResult, ObjString* script) {
    TR_ENTRY;
    ObjClosure* closure = newClosure(&vm.bootFunction);

    bindEntryFn(&vm.core0, closure);
    vm_object_owned(&closure->obj);
    pushEntryElements(&vm.core0);

    enterEntryFunction(&vm.core0);

    InterpretResult result = run(&vm.core0);
    if (result == INTERPRET_OK) {
        *bootstrapResult = pop(&vm.core0);
    } else {
        *bootstrapResult = NIL_VAL;
    }
    TR_EXIT(0);
    return result;
}

InterpretResult bootScript(ObjString* filename) {
    TR_ENTRY;
    bindBootstrapScript("script-boot", 11, bootstrap, sizeof(bootstrap), filename, bootstrap_parameter_offset);

    // Yarg scripts do not return values, so the bootstrap result is discarded.
    Value discardedResult;
    InterpretResult runResult = bootstrapVM(&discardedResult, filename);
    TR_EXIT(0);
    return runResult;
}

InterpretResult compileScript(ObjString* filename, Value* result) {
    bindBootstrapScript("compiler-host", 13, compile_bootstrap, sizeof(compile_bootstrap), filename, compile_bootstrap_parameter_offset);

    // Treat the compile bootstrap as a function, so we get a result.
    InterpretResult runResult = bootstrapVM(result, filename);
    return runResult;
}

InterpretResult bootXIP(void) {
    bindBootstrapCode("boot", 4, xip_bootstrap, sizeof(xip_bootstrap));
    Value discardedResult;
    InterpretResult runResult = bootstrapVM(&discardedResult, NULL);
    return runResult;
}

void unaryIntOp(ObjRoutine* routine, int op) {
    TR_ENTRY;
    assert(op == OP_NEGATE);
    Value i = peek(routine, 0);
    Int *a = AS_INT(i);
    Value negI;
    allocateIntValue(&negI, a->d_);
    int_set_t(a, AS_INT(negI));
    int_neg(AS_INT(negI));
    pop1(routine);
    push(routine, negI);
    vm_value_owned(&negI);
    TR_EXIT(0);
}

void binaryIntOp(ObjRoutine* routine, char const *c)
{
    Value va = peek(routine, 1);
    Value vb = peek(routine, 0);
    Int *a = AS_INT(va);
    Int *b = AS_INT(vb);

    int s = 0;
    switch (*c)
    {
    case '+': case '-':
        s = 1 + (a->d_ > b->d_ ? a->d_ : b->d_);
        break;
    case '*':
        s = a->d_ + b->d_;
        break;
    case '/':
        s = a->d_ ;
        break;
    case '%':
        s = a->d_ > b->d_ ? b->d_ : a->d_;
        if (!int_is_zero(a) && ((a->neg_ && !b->neg_) || (!a->neg_ && b->neg_)))
        {
            s = 1 + (s > b->d_ ? s : b->d_);
        }
        break;
    default:
        assert(!"IntOp");
    }
    if (s > 254) s = 254;
    Value r;
    allocateIntValue(&r, s);
    Int *i = AS_INT(r);
    int_init(i);

    switch (*c)
    {
    case '+': int_add(a, b, i); break;
    case '-': int_sub(a, b, i); break;
    case '*': int_mul(a, b, i); break;
    case '/': int_div(a, b, i, 0); break; // todo - compiler should optimise for /%
    case '%': {
        IntConcrete254 q;
        int_init_concrete254(&q);
        int_div(a, b, (Int *) &q, i); // todo int_div should handle q == 0
        break;
    }
    default:
        assert(!"IntOp");
    }
    popN(routine, 2);
    push(routine, r);
    vm_value_owned(&r);
}

void binaryIntBoolOp(ObjRoutine* routine, char const *op)
{
    Value vb = pop(routine);
    Value va = pop(routine);
    Int *a = AS_INT(va);
    Int *b = AS_INT(vb);
    IntComp ic = int_is(a, b);
    bool r;
    switch (*op)
    {
    case '<':
        assert(op[1] == 0);
        r = ic == INT_LT;
        break;
    case '>':
        assert(op[1] == 0);
        r = ic == INT_GT;
        break;
    case '=':
        assert(op[1] == '=' && op[2] == 0);
        r = ic == INT_EQ;
        break;
    default:
        assert(!"BinaryOp");
    }
    push(routine, BOOL_VAL(r));
}
//
