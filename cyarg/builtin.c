#include "builtin.h"

#include <stdlib.h>
#include <stdio.h>
#include <inttypes.h>
#include <string.h>

#include "common.h"
#include "object.h"
#include "yargobject.h"
#include "vmobject.h"

#include "value.h"
#include "native.h"
#include "routine.h"
#include "vm.h"
#include "debug.h"
#include "fs/fs.h"
#include "xip_library.h"
#include "compiler.h"
#include "channel.h"
#include "yargtype.h"
#include "sync_group.h"
#include "pack.h"
#include "packed_containers.h"

#ifdef CYARG_FEATURE_TEST_SYSTEM
#include "test-system/testSystem.h"
#include "test-system/testBuiltin.h"
#endif

// read from the filesystem, into memory.
// Long term, to be replaced with native yarg, and less
// assumptions about where filesystems live.
// reads:
//  - yarg binary files (returned as uint8[])
//  - text files (returned as string)
// Both are suitable input to load().
bool readYargSourceBuiltin(ObjRoutine* routineContext, int argCount, Value* result) {
    if (argCount != 1) {
        runtimeError(routineContext, "Expected 1 argument but got %d.", argCount);
        return false;
    }
    if (!IS_STRING(peek(routineContext, 0))) {
        runtimeError(routineContext, "Argument to read_yarg_source must be string.");
        return false;
    }

    const char* filename = AS_CSTRING(peek(routineContext, 0));
    char const *dotOn = strrchr(filename, '.');
    if (dotOn != 0 && strcmp(dotOn, ".yb") == 0) {
        size_t file_size = fileSize(filename);

        Value byteBuffer = allocByteArray(file_size);
        push(routineContext, byteBuffer);

        
        readFileIntoBuffer(filename, AS_PACKEDCONTAINER(byteBuffer)->loc, file_size);

        *result = byteBuffer;

        pop(routineContext); // byteBuffer
    }
    else {
        // assume a text file
        char* source = readFile(filename);
        if (source == NULL) {
            runtimeError(routineContext, "Could not read source file '%s'.", filename);
            return false;
        }

        ObjString* sourceString = takeString(source, (int)strlen(source));

        *result = STRING_VAL(sourceString);
    }
    return true;
}


// read from the ROM image, into memory.
// Long term, to be replaced with native yarg, and less
// assumptions about where filesystems live.
// reads:
//  - yarg binary files (returned as uint8[])
//  - text files (returned as string)
// Both are suitable input to load().
bool readYargROMSourceBuiltin(ObjRoutine* routineContext, int argCount, Value* result) {
    if (argCount != 2) {
        runtimeError(routineContext, "Expected 2 arguments but got %d.", argCount);
        return false;
    }
    if (!is_positive_integer(peek(routineContext, 0))) {
        runtimeError(routineContext, "First argument to read_yarg_source must be positive integer.");
        return false;
    }
    if (!is_positive_integer(peek(routineContext, 1))) {
        runtimeError(routineContext, "Second argument to read_yarg_source must be positive integer.");
        return false;
    }

    size_t romFileIndex = as_positive_integer(peek(routineContext, 1));
    size_t format_requested = as_positive_integer(peek(routineContext, 0));

    if (romFileIndex > UINT16_MAX) {
        runtimeError(routineContext, "ROM file index %zu out of range.", romFileIndex);
        return false;
    }

    size_t length;
    const uint8_t* data;
    if (!xipLibraryReadNode(romFileIndex, &data, &length)) {
        runtimeError(routineContext, "Failed to read ROM node %zu.", romFileIndex);
        return false;
    }

    if (format_requested == 1) {
        Value byteArrayValue = createByteArrayAt((uint8_t*)data, length);
        *result = byteArrayValue;
    }
    else if (format_requested == 2) {
        const char* string = (const char*) data;
        ObjString* sourceString = copyString(string, (int)length);
        *result = STRING_VAL(sourceString);
    }
    else {
        runtimeError(routineContext, "Unsupported format requested: %d.", format_requested);
        return false;
    }
    return true;
}

bool compileBuiltin(ObjRoutine* routineContext, int argCount, Value* result) {
    if (argCount != 1) {
        runtimeError(routineContext, "Expected 1 argument but got %d.", argCount);
        return false;
    }
    if (!IS_STRING(peek(routineContext, 0))) {
        runtimeError(routineContext, "Argument to compile must be string.");
        return false;
    }

    Value compileResult = compile(routineContext);
    push(routineContext, compileResult);
    Value compileError = structField(compileResult, 0);
    Value compileFunction = structField(compileResult, 1);

    if (IS_NIL(compileError)) {
        ObjClosure* closure = newClosure(AS_FUNCTION(compileFunction));
        setStructField(compileResult, 1, CLOSURE_VAL(closure));
    }
    pop(routineContext);
    *result = compileResult;
    return true;
}

static Value resultPair(Value error, Value result) {
    Value resultValue = allocValueStructPair("errors", "result");
    setStructField(resultValue, 0, error);
    setStructField(resultValue, 1, result);
    return resultValue;
}

bool loadBuiltin(ObjRoutine* routineContext, int argCount, Value* result) {
    if (argCount != 1) {
        runtimeError(routineContext, "Expected 1 arguments but got %d.", argCount);
        return false;
    }
    Value arg = peek(routineContext, 0);
    
    if (isByteArray(arg)) {
        ObjPackedContainer* container = AS_PACKEDCONTAINER(arg);
        const ObjConcreteYargTypeArray* arrayType = (const ObjConcreteYargTypeArray*) arg.type;
        uint8_t* buffer = (uint8_t*)container->loc;
        ObjFunction* function = loadPackageFromBuffer(routineContext, buffer, arrayType->cardinality);
        Value functionVal = function ? FUNCTION_VAL(function) : NIL_VAL;
        push(routineContext, functionVal);
        Value loadResult = resultPair(NIL_VAL, functionVal);
        pop(routineContext);
        push(routineContext, loadResult);

        setStructField(loadResult, 1, functionVal);
    } else if (IS_STRING(arg)) {
        Value compileResult = compile(routineContext);
        push(routineContext, compileResult);
        Value compileError = structField(compileResult, 0);
        Value compileFunction = structField(compileResult, 1);

        Value loadResult = resultPair(compileError, NIL_VAL);
        push(routineContext, loadResult);
        if (IS_NIL(compileError)) {
            setStructField(loadResult, 1, compileFunction);
        }
        popN(routineContext, 2);
        push(routineContext, loadResult);
    } else {
        runtimeError(routineContext, "Argument to load must be a byte array or a string.");
        return false;
    }

    Value loadResult = peek(routineContext, 0);
    Value functionVal = structField(loadResult, 1);

    if (!IS_NIL(functionVal)) {
        push(routineContext, functionVal);
        ObjClosure* closure = newClosure(AS_FUNCTION(functionVal));
        setStructField(loadResult, 1, CLOSURE_VAL(closure));
        pop(routineContext);
    }

    pop(routineContext);
    *result = loadResult;
    return true;
}

bool makeChannelBuiltin(ObjRoutine* routine, int argCount, Value* result) {
    if (argCount >= 2) {
        runtimeError(routine, "Expected 0 or 1 arguments but got %d.", argCount);
        return false;
    }
    Value valCapacity;
    if (argCount == 0) {
        valCapacity = UI32_VAL(1);
    } else {
        Value arg1 = peek(routine, 0);
        if (!is_positive_integer(arg1)) {
            runtimeError(routine, "Expected a positive integer");
            return false;
        }
        valCapacity = arg1;
    }

    size_t capacity = as_positive_integer(valCapacity);

    ObjChannelContainer* channel = newChannel(routine, capacity);
    if (channel == NULL) {
        return false;
    } else {
        *result = CHANNEL_VAL((Obj*)channel);
        return true;
    }
}

bool sendChannelBuiltin(ObjRoutine* routine, int argCount, Value* result) {
    if (argCount != 2) {
        runtimeError(routine, "Expected 2 arguments, got %d.", argCount);
        return false;
    }

    Value channelVal = peek(routine, 1);
    Value dataVal = peek(routine, 0);

    if (!IS_CHANNEL(channelVal)) {
        runtimeError(routine, "Argument must be a channel.");
        return false;
    }

    ObjChannelContainer* channel = AS_CHANNEL(channelVal);
    sendChannel(channel, dataVal);

    return true;
}

bool shareChannelBuiltin(ObjRoutine* routine, int argCount, Value* result) {
    if (argCount != 2) {
        runtimeError(routine, "Expected 2 arguments, got %d.", argCount);
        return false;
    }

    Value channelVal = peek(routine, 1);
    Value dataVal = peek(routine, 0);
    
    if (!IS_CHANNEL(channelVal)) {
        runtimeError(routine, "Argument must be a channel.");
        return false;
    }

    ObjChannelContainer* channel = AS_CHANNEL(channelVal);
    bool overflow = shareChannel(channel, dataVal);
    *result = BOOL_VAL(overflow);

    return true;
}

bool cpeekBuiltin(ObjRoutine* routine, int argCount, Value* result) {
    if (argCount != 1) {
        runtimeError(routine, "Expected 1 arguments, got %d.", argCount);
        return false;
    }

    Value channelVal = peek(routine, 0);

    if (!IS_CHANNEL(channelVal)) {
        runtimeError(routine, "Argument must be a channel.");
        return false;
    }

    ObjChannelContainer* channel = AS_CHANNEL(channelVal);
    *result = peekChannel(channel);

    return true;
}

bool makeSyncGroupBuiltin(ObjRoutine* routineContext, int argCount, Value* result) {
    if (argCount != 1) {
        runtimeError(routineContext, "Expected 1 argument but got %d.", argCount);
        return false;
    }
    Value items = peek(routineContext, 0);
    if (!IS_UNIFORMARRAY(items)) {
        runtimeError(routineContext, "Expected an array.");
        return false;
    }
    ObjConcreteYargTypeArray* t = (ObjConcreteYargTypeArray*)items.type;
    if (t->element_type == NULL) {
        for (size_t i = 0; i < t->cardinality; i++) {
            Value element = arrayElement(items, i);
            if (!IS_CHANNEL(element)) {
                runtimeError(routineContext, "Array must contain only channel items.");
                return false;
            }
        }
    } else if (t->element_type->yt != TypeChannel) {
        runtimeError(routineContext, "Array must contain only channel items.");
        return false;
    }

    ObjSyncGroup* group = newSyncGroup(routineContext, items);

    *result = SYNCGROUP_VAL((Obj*)group);
    return true;
}

bool makeRoutineBuiltin(ObjRoutine* routineContext, int argCount, Value* result) {
    if (argCount != 1) {
        runtimeError(routineContext, "Expected 1 argument but got %d.", argCount);
        return false;
    }
    if (!IS_CLOSURE(peek(routineContext, 0))) {
        runtimeError(routineContext, "Argument to make_routine must be a function.");
        return false;
    }

    ObjClosure* closure = AS_CLOSURE(peek(routineContext, 0));
    ObjRoutine* routine = newRoutine();

    if (bindEntryFn(routine, closure)) {
        *result = ROUTINE_VAL(routine);
        return true;
    }
    else {
        runtimeError(routineContext, "Function must take 0 or 1 arguments.");
        return false;
    }
}

bool resumeBuiltin(ObjRoutine* routineContext, int argCount, Value* result) {
    if (argCount < 1 || argCount > 2) {
        runtimeError(routineContext, "Expected one or two arguments to resume.");
        return false;
    }

    Value argVal = NIL_VAL;
    Value routineVal = NIL_VAL;
    if (argCount == 2) {
        argVal = peek(routineContext, 0);
        routineVal = peek(routineContext, 1);
    } else if (argCount == 1) {
        routineVal = peek(routineContext, 0);
    }

    if (!IS_ROUTINE(routineVal)) {
        runtimeError(routineContext, "Argument to resume must be a routine.");
        return false;
    }

    ObjRoutine* target = AS_ROUTINE(routineVal);

    if (target->state != EXEC_SUSPENDED && target->state != EXEC_UNBOUND) {
        runtimeError(routineContext, "routine must be suspended or unbound to resume.");
        return false;
    }

    return resumeRoutine(routineContext, target, argCount == 2 ? 1 : 0, argVal, result);
}

bool startBuiltin(ObjRoutine* routineContext, int argCount, Value* result) {
    if (argCount < 1 || argCount > 2) {
        runtimeError(routineContext, "Expected one or two arguments to start.");
        return false;
    }

    Value argVal = NIL_VAL;
    Value targetRoutineVal = NIL_VAL;
    if (argCount == 2) {
        argVal = peek(routineContext, 0);
        targetRoutineVal = peek(routineContext, 1);
    } else if (argCount == 1) {
        targetRoutineVal = peek(routineContext, 0);
    }

    if (!IS_ROUTINE(targetRoutineVal)) {
        runtimeError(routineContext, "Argument to start must be a routine.");
        return false;
    }

    ObjRoutine* target = AS_ROUTINE(targetRoutineVal);

    return startRoutine(routineContext, target, argCount == 2 ? 1 : 0, argVal);
}

bool receiveBuiltin(ObjRoutine* routine, int argCount, Value* result) {
    if (argCount != 1) {
        runtimeError(routine, "Expected 1 arguments, got %d.", argCount);
        return false;
    }

    Value targetVal = peek(routine, 0);

    if (!IS_CHANNEL(targetVal) && !IS_ROUTINE(targetVal) && !IS_SYNCGROUP(targetVal)) {
        runtimeError(routine, "Argument must be a channel, a routine or a sync group.");
        return false;
    }

    if (IS_CHANNEL(targetVal)) {
        *result = receiveChannel(AS_CHANNEL(targetVal));
    } 
    else if (IS_ROUTINE(targetVal)) {
        return receiveFromRoutine(AS_ROUTINE(targetVal), result);
    } else if (IS_SYNCGROUP(targetVal)) {
        *result = receiveSyncGroup(AS_SYNCGROUP(targetVal));
        return true;
    }
    return true;
}

bool peekBuiltin(ObjRoutine* routineContext, int argCount, Value* result) {

    Value address = peek(routineContext, 0);

    if (!(isAddressValue(address) || isUint32Pointer(address))) {
        runtimeError(routineContext, "Expected an address or pointer.");
        return false;
    }

    uintptr_t nominal_address = 0;
    if (IS_POINTER(address)) {
        nominal_address = (uintptr_t) AS_PACKEDCONTAINER(address)->loc;
    } else {
        nominal_address = AS_ADDRESS(address);
    }

#if defined(CYARG_SELF_HOSTED)
    volatile uint32_t* reg = (volatile uint32_t*) nominal_address;
    uint32_t res = *reg;
    *result = UI32_VAL(res);
#elif defined(CYARG_OS_HOSTED)
#ifdef CYARG_FEATURE_TEST_SYSTEM
    *result = SIZE_T_UI_VAL(tsRead(nominal_address));
#else
    *result = SIZE_T_UI_VAL(0);
#endif
    printf("peek(%p) -> %x\n", (void*)nominal_address, AS_UI32(*result));
#endif
    return true;
}

bool lenBuiltin(ObjRoutine* routineContext, int argCount, Value* result) {
    if (argCount != 1) {
        runtimeError(routineContext, "Expected 1 argument, but got %d.", argCount);
        return false;
    }

    Value res = op_len(routineContext);
    if (!IS_NIL(res)) { 
        *result = res;
        return true;
    } else {
        return false;
    }
}

bool pinBuiltin(ObjRoutine* routineContext, int argCount, Value* result) {
    if (argCount != 1) {
        runtimeError(routineContext, "Expected 1 argument, but got %d.", argCount);
        return false;
    }

    Value arg = peek(routineContext, 0);
    if (IS_ROUTINE(arg)) {
        ObjRoutine* isrRoutine = AS_ROUTINE(arg);
        if (isrRoutine->entryFunction->function->arity != 0) {
            runtimeError(routineContext, "Can only pin routines with 0 argument entry functions.");
            return false;        
        }

        uintptr_t addr;
        if (pinRoutine(isrRoutine, &addr)) {
            *result = ADDRESS_VAL(addr);
            return true;
        } else {
            runtimeError(routineContext, "No more pinned routines available.");
            return false;
        }
    } else if (IS_UNIFORMARRAY(arg)) {
        *result = pinPackedValueContainer(arg);
        return true;
    } else if (IS_ADDRESS(arg)) {
        *result = arg;
        return true;
    } else if (IS_POINTER(arg)) {
        *result = pinPackedValueContainer(arg);
        return true;
    } else {
        runtimeError(routineContext, "Expected a routine, uniform array, pointer or address.");
        return false;
    }
}

Value createPointerAndTarget(ObjRoutine* routineContext, const ObjConcreteYargType* targetType) {

    const ObjConcreteYargType* pointerType = newYargPointerType(targetType);
    push(routineContext, YARGTYPE_VAL(pointerType));

    Value targetVal = newPackedValueContainer(targetType);
    ObjPackedContainer* targetContainer = AS_PACKEDCONTAINER(targetVal);

    Value pointerVal = createPackedContainerFor(targetContainer, 0, pointerType);
    pop(routineContext);
    return pointerVal;
}

bool new_Builtin(ObjRoutine* routineContext, int argCount, Value* result) {

    Value typeToCreate = NIL_VAL;
    if (argCount == 0) {
        typeToCreate = NIL_VAL;
    } else if (argCount == 1 && IS_YARGTYPE(peek(routineContext, 0))) {
        typeToCreate = peek(routineContext, 0);
    } else if (argCount == 1 && IS_NIL(peek(routineContext, 0))) {
        typeToCreate = NIL_VAL;
    } else {
        runtimeError(routineContext, "Expected a type to create.");
        return false;
    }

    if (IS_NIL(typeToCreate)) {
        // make an 'any' cell, ie a heap allocated Value.
        *result = createPointerAndTarget(routineContext, NULL);
        return true;
    }

    ConcreteYargType typeRequested = AS_YARGTYPE(typeToCreate)->yt;
    switch (typeRequested) {
        case TypeBool:
        case TypeDouble:
        case TypeInt8:
        case TypeUint8:
        case TypeInt16:
        case TypeUint16:
        case TypeInt32:
        case TypeUint32:
        case TypeInt64:
        case TypeUint64:
        case TypeStruct: {
            *result = createPointerAndTarget(routineContext, AS_YARGTYPE(typeToCreate));
            return true;
        }
        case TypeArray:
            // TODO: revisit when arrays become value types.
            *result = defaultValue(typeToCreate);
            return true;

        case TypeMap: {
            // TODO: revisit if maps become value types.
            if (isSupportedMapKeyType(AS_YARGTYPE(typeToCreate))) {
                ObjMap *map = newMap((ObjConcreteYargTypeMap*)AS_YARGTYPE(typeToCreate));
                *result = MAP_VAL(map);
                return true;
            } else {
                runtimeError(routineContext, "Unsupported map key type.");
                return false;
            }
        }
        case TypeInt:
        case TypeAddress:
            return false; // both a bug!

        case TypeString:
        case TypeClass:
        case TypeInstance:
        case TypeFunction:
        case TypeRoutine:
        case TypeChannel:
        case TypeSyncGroup:
        case TypePointer: 
        case TypeYargType:
            return false; // unsupported (meaningless for types that can be nil)
    }
    return false;
}

bool uint64Builtin(ObjRoutine* routineContext, int argCount, Value* result) {
    Value arg = peek(routineContext, 0);
    if (IS_I8(arg)) {
        *result = UI64_VAL(AS_I8(arg));
        return true;
    } else if (IS_UI8(arg)) {
        *result = UI64_VAL(AS_UI8(arg));
        return true;
    } else if (IS_I16(arg)) {
        *result = UI64_VAL(AS_I16(arg));
        return true;
    } else if (IS_UI16(arg)) {
        *result = UI64_VAL(AS_UI16(arg));
        return true;
    } else if (IS_I32(arg)) {
        *result = UI64_VAL(AS_I32(arg));
        return true;
    } else if (IS_UI32(arg)) {
        *result = UI64_VAL(AS_UI32(arg));
        return true;
    } else if (IS_UI64(arg)) {
        *result = arg;
        return true;
    } else if (IS_I64(arg) && AS_I64(arg) >= 0) {
        *result = UI64_VAL(AS_I64(arg));
        return true;
    } else if (IS_INT(arg)) {
        Int *i = AS_INT(arg);
        if (int_is_range(i, 0, UINT64_MAX) == INT_WITHIN)
        {
            *result = UI64_VAL(int_to_u64(i));
            return true;
        }
    } else if (IS_STRING(arg)) {
        char *end;
        uint64_t i = strtoull(AS_CSTRING(arg), &end, 10);
        if (*end == 0)
        {
            *result = UI64_VAL(i);
            return true;
        }
    } else if (IS_DOUBLE(arg)) {
        double f = AS_DOUBLE(arg);
        if (f >= 0.0 && f <= UINT64_MAX)
        {
            *result = UI64_VAL((uint64_t) f);
            return true;
        }
    }
    return false;
}

bool int64Builtin(ObjRoutine* routineContext, int argCount, Value* result) {
    Value arg = peek(routineContext, 0);
    if (IS_I8(arg)) {
        *result = I64_VAL(AS_I8(arg));
        return true;
    } else if (IS_I16(arg)) {
        *result = I64_VAL(AS_I16(arg));
        return true;
    } else if (IS_I32(arg)) {
        *result = I64_VAL(AS_I32(arg));
        return true;
    } else if (IS_I64(arg)) {
        *result = arg;
        return true;
    } else if (IS_UI8(arg)) {
        *result = I64_VAL(AS_UI8(arg));
        return true;
    } else if (IS_UI16(arg)) {
        *result = I64_VAL(AS_UI16(arg));
        return true;
    } else if (IS_UI32(arg)) {
        *result = I64_VAL(AS_UI32(arg));
        return true;
    } else if (IS_UI64(arg) && AS_UI64(arg) <= INT64_MAX) {
        *result = I64_VAL(AS_UI64(arg));
        return true;
    } else if (IS_INT(arg)) {
        Int *i = AS_INT(arg);
        if (int_is_range(i, INT64_MIN, INT64_MAX) == INT_WITHIN)
        {
            *result = I64_VAL(int_to_i64(i));
            return true;
        }
    } else if (IS_STRING(arg)) {
        char *end;
        int64_t i = strtoll(AS_CSTRING(arg), &end, 10);
        if (*end == 0)
        {
            *result = I64_VAL(i);
            return true;
        }
    } else if (IS_DOUBLE(arg)) {
        double f = AS_DOUBLE(arg);
        if (f >= INT16_MIN && f <= INT16_MAX)
        {
            *result = I64_VAL((int64_t) f);
            return true;
        }
    }
    return false;
}

bool uint32Builtin(ObjRoutine* routineContext, int argCount, Value* result) {
    Value arg = peek(routineContext, 0);
    if (IS_I8(arg) && AS_I8(arg) >= 0) {
        *result = UI32_VAL(AS_I8(arg));
        return true;
    } else if (IS_I16(arg) && AS_I16(arg) >= 0) {
        *result = UI32_VAL(AS_I16(arg));
        return true;
    } else if (IS_I32(arg) && AS_I32(arg) >= 0) {
        *result = UI32_VAL(AS_I32(arg));
        return true;
    } else if (IS_I64(arg) && AS_I64(arg) >= 0 && AS_I64(arg) < UINT32_MAX) {
        *result = UI32_VAL((uint32_t)AS_I64(arg));
        return true;
    } else if (IS_UI8(arg)) {
        *result = UI32_VAL(AS_UI8(arg));
        return true;
    } else if (IS_UI16(arg)) {
        *result = UI32_VAL(AS_UI16(arg));
        return true;
    } else if (IS_UI32(arg)) {
        *result = arg;
        return true;
    } else if (IS_UI64(arg) && AS_UI64(arg) <= UINT32_MAX) {
        *result = UI32_VAL((uint32_t)AS_UI64(arg));
        return true;
    } else if (IS_INT(arg)) {
        Int *i = AS_INT(arg);
        if (int_is_range(i, 0, UINT32_MAX) == INT_WITHIN)
        {
            *result = UI32_VAL(int_to_u32(i));
            return true;
        }
    } else if (IS_STRING(arg)) {
        char *end;
        uint64_t i = strtoull(AS_CSTRING(arg), &end, 10);
        if (*end == 0 && i <= UINT32_MAX)
        {
            *result = UI32_VAL((uint32_t) i);
            return true;
        }
    } else if (IS_DOUBLE(arg)) {
        double f = AS_DOUBLE(arg);
        if (f >= 0.0 && f <= UINT32_MAX)
        {
            *result = UI32_VAL((uint32_t) f);
            return true;
        }
    }
    return false;
}

bool int32Builtin(ObjRoutine* routineContext, int argCount, Value* result) {
    Value arg = peek(routineContext, 0);
    if (IS_I8(arg)) {
        *result = I32_VAL(AS_I8(arg));
        return true;
    } else if (IS_I16(arg)) {
        *result = I32_VAL(AS_I16(arg));
        return true;
    } else if (IS_I32(arg)) {
        *result = arg;
        return true;
    } else if (IS_I64(arg) && AS_I64(arg) >= INT32_MIN && AS_I64(arg) <= INT32_MAX) {
        *result = I32_VAL((int32_t)AS_I64(arg));
        return true;
    } else if (IS_UI8(arg)) {
        *result = I32_VAL(AS_UI8(arg));
        return true;
    } else if (IS_UI16(arg)) {
        *result = I32_VAL(AS_UI16(arg));
        return true;
    } else if (IS_UI32(arg) && AS_UI32(arg) <= INT32_MAX) {
        *result = I32_VAL(AS_UI32(arg));
        return true;
    } else if (IS_UI64(arg) && AS_UI64(arg) <= INT32_MAX) {
        *result = I32_VAL((int32_t)AS_UI64(arg));
        return true;
    } else if (IS_INT(arg)) {
        Int *i = AS_INT(arg);
        if (int_is_range(i, INT32_MIN, INT32_MAX) == INT_WITHIN)
        {
            *result = I32_VAL(int_to_i32(i));
            return true;
        }
    } else if (IS_STRING(arg)) {
        char *end;
        int64_t i = strtoll(AS_CSTRING(arg), &end, 10);
        if (*end == 0 && i >= INT32_MIN && i <= INT32_MAX)
        {
            *result = I32_VAL((int32_t) i);
            return true;
        }
    } else if (IS_DOUBLE(arg)) {
        double f = AS_DOUBLE(arg);
        if (f >= INT32_MIN && f <= INT32_MAX)
        {
            *result = I32_VAL((int32_t) f);
            return true;
        }
    } else if (IS_DOUBLE(arg)) {
        double f = AS_DOUBLE(arg);
        if (f >= INT32_MIN && f <= INT32_MAX)
        {
            *result = I32_VAL((int32_t) f);
            return true;
        }
    }
    return false;
}

bool uint16Builtin(ObjRoutine* routineContext, int argCount, Value* result) {
    Value arg = peek(routineContext, 0);
    if (IS_I8(arg) && AS_I8(arg) >= 0) {
        *result = UI16_VAL(AS_I8(arg));
        return true;
    } else if (IS_I16(arg) && AS_I16(arg) >= 0) {
        *result = UI16_VAL(AS_I16(arg));
        return true;
    } else if (IS_I32(arg) && AS_I32(arg) >= 0 && AS_I32(arg) <= UINT16_MAX) {
        *result = UI16_VAL(AS_I32(arg));
        return true;
    } else if (IS_I64(arg) && AS_I64(arg) >= 0 && AS_I64(arg) <= UINT16_MAX) {
        *result = UI16_VAL(AS_I64(arg));
        return true;
    } else if (IS_UI8(arg)) {
        *result = UI16_VAL(AS_UI8(arg));
        return true;
    } else if (IS_UI16(arg)) {
        *result = arg;
        return true;
    } else if (IS_UI32(arg) && AS_UI32(arg) <= UINT16_MAX) {
        *result = UI16_VAL(AS_UI32(arg));
        return true;
    } else if (IS_UI64(arg) && AS_UI64(arg) <= UINT16_MAX) {
        *result = UI16_VAL(AS_UI64(arg));
        return true;
    } else if (IS_INT(arg)) {
        Int *i = AS_INT(arg);
        if (int_is_range(i, 0, UINT16_MAX) == INT_WITHIN)
        {
            *result = UI16_VAL((uint16_t) int_to_u32(i));
            return true;
        }
    } else if (IS_STRING(arg)) {
        char *end;
        uint64_t i = strtoull(AS_CSTRING(arg), &end, 10);
        if (*end == 0 && i <= UINT16_MAX)
        {
            *result = UI16_VAL((uint16_t) i);
            return true;
        }
    } else if (IS_DOUBLE(arg)) {
        double f = AS_DOUBLE(arg);
        if (f >= 0.0 && f <= UINT16_MAX)
        {
            *result = UI16_VAL((uint16_t) f);
            return true;
        }
    }
    return false;
}

bool int16Builtin(ObjRoutine* routineContext, int argCount, Value* result) {
    Value arg = peek(routineContext, 0);
    if (IS_I8(arg)) {
        *result = I16_VAL(AS_I8(arg));
        return true;
    } else if (IS_I16(arg)) {
        *result = arg;
        return true;
    } else if (IS_I32(arg) && AS_I32(arg) >= INT16_MIN && AS_I32(arg) <= INT16_MAX) {
        *result = I16_VAL(AS_I32(arg));
        return true;
    } else if (IS_I64(arg) && AS_I64(arg) >= INT16_MIN && AS_I64(arg) <= INT16_MAX) {
        *result = I16_VAL(AS_I64(arg));
        return true;
    } else if (IS_UI8(arg)) {
        *result = I16_VAL(AS_UI8(arg));
        return true;
    } else if (IS_UI16(arg) && AS_UI16(arg) <= INT16_MAX) {
        *result = I16_VAL(AS_UI16(arg));
        return true;
    } else if (IS_UI32(arg) && AS_UI32(arg) <= INT16_MAX) {
        *result = I16_VAL(AS_UI32(arg));
        return true;
    } else if (IS_UI64(arg) && AS_UI64(arg) <= INT16_MAX) {
        *result = I16_VAL(AS_UI64(arg));
        return true;
    } else if (IS_INT(arg)) {
        Int *i = AS_INT(arg);
        if (int_is_range(i, INT16_MIN, INT16_MAX) == INT_WITHIN)
        {
            *result = I16_VAL((int16_t) int_to_i32(i));
            return true;
        }
    } else if (IS_STRING(arg)) {
        char *end;
        int64_t i = strtoll(AS_CSTRING(arg), &end, 10);
        if (*end == 0 && i >= INT16_MIN && i <= INT16_MAX)
        {
            *result = I16_VAL((int16_t) i);
            return true;
        }
    } else if (IS_DOUBLE(arg)) {
        double f = AS_DOUBLE(arg);
        if (f >= INT16_MIN && f <= INT16_MAX)
        {
            *result = I16_VAL((int16_t) f);
            return true;
        }
    }
    return false;
}

bool uint8Builtin(ObjRoutine* routineContext, int argCount, Value* result) {
    Value arg = peek(routineContext, 0);
    if (IS_I8(arg) && AS_I8(arg) >= 0) {
        *result = UI8_VAL(AS_I8(arg));
        return true;
    } else if (IS_I16(arg) && AS_I16(arg) >= 0 && AS_I16(arg) <= UINT8_MAX) {
        *result = UI8_VAL(AS_I16(arg));
        return true;
    } else if (IS_I32(arg) && AS_I32(arg) >= 0 && AS_I32(arg) <= UINT8_MAX) {
        *result = UI8_VAL(AS_I32(arg));
        return true;
    } else if (IS_I64(arg) && AS_I64(arg) >= 0 && AS_I64(arg) <= UINT8_MAX) {
        *result = UI8_VAL(AS_I64(arg));
        return true;
    } else if (IS_UI8(arg)) {
        *result = arg;
        return true;
    } else if (IS_UI32(arg) && AS_UI32(arg) <= UINT8_MAX) {
        *result = UI8_VAL(AS_UI32(arg));
        return true;
    } else if (IS_UI16(arg) && AS_UI16(arg) <= UINT8_MAX) {
        *result = UI8_VAL(AS_UI16(arg));
        return true;
    } else if (IS_UI64(arg) && AS_UI64(arg) <= UINT8_MAX) {
        *result = UI8_VAL(AS_UI64(arg));
        return true;
    } else if (IS_INT(arg)) {
        Int *i = AS_INT(arg);
        if (int_is_range(i, 0, UINT8_MAX) == INT_WITHIN)
        {
            *result = UI8_VAL((uint8_t) int_to_u32(i));
            return true;
        }
    } else if (IS_STRING(arg)) {
        char *end;
        uint64_t i = strtoull(AS_CSTRING(arg), &end, 10);
        if (*end == 0 && i <= UINT8_MAX)
        {
            *result = UI8_VAL((uint8_t) i);
            return true;
        }
    } else if (IS_DOUBLE(arg)) {
        double f = AS_DOUBLE(arg);
        if (f >= 0.0 && f <= UINT8_MAX)
        {
            *result = UI8_VAL((uint8_t) f);
            return true;
        }
    }
    return false;
}

bool int8Builtin(ObjRoutine* routineContext, int argCount, Value* result) {
    Value arg = peek(routineContext, 0);
    if (IS_I8(arg)) {
        *result = arg;
        return true;
    } else if (IS_I16(arg) && AS_I16(arg) >= INT8_MIN && AS_I16(arg) <= INT8_MAX) {
        *result = I8_VAL(AS_I16(arg));
        return true;
    } else if (IS_I32(arg) && AS_I32(arg) >= INT8_MIN && AS_I32(arg) <= INT8_MAX) {
        *result = I8_VAL(AS_I32(arg));
        return true;
    } else if (IS_I64(arg) && AS_I64(arg) >= INT8_MIN && AS_I64(arg) <= INT8_MAX) {
        *result = I8_VAL(AS_I64(arg));
        return true;
    } else if (IS_UI8(arg) && AS_UI8(arg) <= INT8_MAX) {
        *result = I8_VAL(AS_UI8(arg));
        return true;
    } else if (IS_UI16(arg) && AS_UI16(arg) <= INT8_MAX) {
        *result = I8_VAL(AS_UI16(arg));
        return true;
    } else if (IS_UI32(arg) && AS_UI32(arg) <= INT8_MAX) {
        *result = I8_VAL(AS_UI32(arg));
        return true;
    } else if (IS_UI64(arg) && AS_UI64(arg) <= INT8_MAX) {
        *result = I8_VAL(AS_UI64(arg));
        return true;
    } else if (IS_INT(arg)) {
        Int *i = AS_INT(arg);
        if (int_is_range(i, INT8_MIN, INT8_MAX) == INT_WITHIN)
        {
            *result = I8_VAL((int8_t) int_to_i32(i));
            return true;
        }
    } else if (IS_STRING(arg)) {
        char *end;
        int64_t i = strtoll(AS_CSTRING(arg), &end, 10);
        if (*end == 0 && i >= INT8_MIN && i <= INT8_MAX)
        {
            *result = I8_VAL((int8_t) i);
            return true;
        }
    } else if (IS_DOUBLE(arg)) {
        double f = AS_DOUBLE(arg);
        if (f >= INT8_MIN && f <= INT8_MAX)
        {
            *result = I8_VAL((int8_t) f);
            return true;
        }
    }
    return false;
}

bool intBuiltin(ObjRoutine* routineContext, int argCount, Value* result) {
    Value arg = peek(routineContext, 0);
    int64_t i;
    size_t s;
    if (IS_I8(arg)) { // todo: optimise with switch
        i = AS_I8(arg);
        s = 1;
    } else if (IS_I16(arg)) {
        i = AS_I16(arg);
        s = 1;
    } else if (IS_I32(arg)) {
        i = AS_I32(arg);
        s = 2;
    } else if (IS_I64(arg)) {
        i = AS_I64(arg);
        s = 4;
    } else if (IS_UI8(arg)) {
        i = AS_UI8(arg);
        s = 1;
    } else if (IS_UI16(arg)) {
        i = AS_UI16(arg);
        s = 1;
    } else if (IS_UI32(arg)) {
        i = AS_UI32(arg);
        s = 2;
    } else if (IS_UI64(arg)) {
        uint64_t u = AS_UI64(arg);
        allocateIntValueFromCuint64(result, u);
        return true;
    } else if (IS_STRING(arg)) {
        char *s = AS_CSTRING(arg);
        int il = INT_DIGITS_FOR_S(strlen(s));
        allocateIntValue(result, il);
        int_set_s(s, AS_INT(*result));
        return true;
    } else if (IS_INT(arg)) {
        Int *from = AS_INT(arg);
        int il = from->d_;
        allocateIntValue(result, il);
        int_set_t(from, AS_INT(*result));
        return true;
    } else if (IS_DOUBLE(arg)) { // todo  handle floats larger than int64
        double f = AS_DOUBLE(arg);
        char sb[310];
        sprintf(sb, "%.0f", f);
        ObjInt *newObj = ALLOCATE_OBJ(ObjInt, OBJ_INT);
        result->as.obj = &newObj->obj;
        result->type = VAL_OBJ;
        int_set_s(sb, &newObj->bigInt);
        return true;
    } else {
        return false;
    }

    allocateIntValue(result, s);
    int_set_i(i, AS_INT(*result)); // todo: optimise as only IS_I64 has obj_
    return true;
}

bool floatBuiltin(ObjRoutine* routineContext, int argCount, Value* result) {
    Value arg = peek(routineContext, 0);
    double f;
    if (IS_I8(arg)) {
        f = AS_I8(arg);
    } else if (IS_I16(arg)) {
        f = AS_I16(arg);
    } else if (IS_I32(arg)) {
        f = AS_I32(arg);
    } else if (IS_I64(arg)) {
        f = AS_I64(arg);
    } else if (IS_UI8(arg)) {
        f = AS_UI8(arg);
    } else if (IS_UI16(arg)) {
        f = AS_UI16(arg);
    } else if (IS_UI32(arg)) {
        f = AS_UI32(arg);
    } else if (IS_UI64(arg)) {
        f = AS_UI64(arg);
    } else if (IS_STRING(arg))  {
        char *end;
        f = strtod(AS_CSTRING(arg), &end);
        if (*end != 0)
        {
            return false;
        }
    } else if (IS_INT(arg)) {
        char sb[INT_STRLEN_FOR_INT254];
        Int *i = AS_INT(arg);
        char const *s = int_to_s(i, sb, INT_STRLEN_FOR_INT254);
        char *end;
        f = strtod(s, &end);
        if (*end != 0)
        {
            return false;
        }
    } else if (IS_DOUBLE(arg)) {
        f = AS_DOUBLE(arg);
    } else {
        return false;
    }
    *result = DOUBLE_VAL(f);
    return true;
}

bool stringBuiltin(ObjRoutine* routineContext, int argCount, Value* result) {
    Value arg = peek(routineContext, 0);
    ObjString* representation = valueToString(arg);
    *result = STRING_VAL(representation);
    return true;
}

ObjBuiltin* newBuiltin(BuiltinFun function) {
    ObjBuiltin* builtin = ALLOCATE_OBJ(ObjBuiltin, OBJ_BUILTIN);
    builtin->function = function;
    return builtin;
}

BuiltinFun getBuiltinFunction(uint8_t builtin) {
    switch (builtin) {
        case BUILTIN_PEEK: return peekBuiltin;
        case BUILTIN_READ_YARG_SOURCE: return readYargSourceBuiltin;
        case BUILTIN_READ_XIP_FILE: return readYargROMSourceBuiltin;
        case BUILTIN_COMPILE: return compileBuiltin;
        case BUILTIN_MAKE_ROUTINE: return makeRoutineBuiltin;
        case BUILTIN_RESUME: return resumeBuiltin;
        case BUILTIN_START: return startBuiltin;
        case BUILTIN_MAKE_CHANNEL: return makeChannelBuiltin;
        case BUILTIN_SEND: return sendChannelBuiltin;
        case BUILTIN_RECEIVE: return receiveBuiltin;
        case BUILTIN_SHARE: return shareChannelBuiltin;
        case BUILTIN_CPEEK: return cpeekBuiltin;
        case BUILTIN_MAKE_SYNCGROUP: return makeSyncGroupBuiltin;
        case BUILTIN_LEN: return lenBuiltin;
        case BUILTIN_PIN: return pinBuiltin;
        case BUILTIN_NEW: return new_Builtin;
        case BUILTIN_INT8: return int8Builtin;
        case BUILTIN_INT16: return int16Builtin;
        case BUILTIN_UINT16: return uint16Builtin;
        case BUILTIN_UINT8: return uint8Builtin;
        case BUILTIN_INT32: return int32Builtin;
        case BUILTIN_UINT32: return uint32Builtin;
        case BUILTIN_INT64: return int64Builtin;
        case BUILTIN_UINT64: return uint64Builtin;
        case BUILTIN_INT: return intBuiltin;
        case BUILTIN_MFLOAT64: return floatBuiltin;
        case BUILTIN_STRING: return stringBuiltin;
        case BUILTIN_LOAD: return loadBuiltin;
#ifndef CYARG_FEATURE_TEST_SYSTEM
        default: return NULL;
#else
        default: return getTestSystemBuiltin(builtin);
#endif
    }
}

ObjString* builtinToString(const ObjBuiltin* builtin) {
    if (builtin->function == &stringBuiltin) {
        return copyString("string", 6);
    }
    else if (builtin->function == &int8Builtin) {
        return copyString("int8", 4);
    }
    else if (builtin->function == &int16Builtin) {
        return copyString("int16", 5);
    }
    else if (builtin->function == &uint16Builtin) {
        return copyString("uint16", 6);
    }
    else if (builtin->function == &uint8Builtin) {
        return copyString("uint8", 5);
    }
    else if (builtin->function == &int32Builtin) {
        return copyString("int32", 5);
    }
    else if (builtin->function == &uint32Builtin) {
        return copyString("uint32", 6);
    }
    else if (builtin->function == &int64Builtin) {
        return copyString("int64", 5);
    }
    else if (builtin->function == &uint64Builtin) {
        return copyString("uint64", 6);
    }
    else if (builtin->function == &intBuiltin) {
        return copyString("int", 3);
    }
    else if (builtin->function == &floatBuiltin) {
        return copyString("mfloat64", 8);
    }
    else if (builtin->function == &peekBuiltin) {
        return copyString("peek", 4);
    }
    else if (builtin->function == &loadBuiltin) {
        return copyString("load", 4);
    }
    else if (builtin->function == &new_Builtin) {
        return copyString("new", 3);
    }
    else if (builtin->function == &lenBuiltin) {
        return copyString("len", 3);
    }
    else if (builtin->function == &readYargSourceBuiltin) {
        return copyString("read_yarg_source", 16);
    }
    else if (builtin->function == &readYargROMSourceBuiltin) {
        return copyString("vm_read_xip_file", 15);
    }
    else if (builtin->function == &compileBuiltin) {
        return copyString("compile", 7);
    }
    else if (builtin->function == &makeRoutineBuiltin) {
        return copyString("make_routine", 12);
    }
    else if (builtin->function == &resumeBuiltin) {
        return copyString("resume", 6);
    }
    else if (builtin->function == &startBuiltin) {
        return copyString("start", 5);
    }
    else if (builtin->function == &makeChannelBuiltin) {
        return copyString("make_channel", 12);
    }
    else if (builtin->function == &sendChannelBuiltin) {
        return copyString("send", 4);
    }
    else if (builtin->function == &receiveBuiltin) {
        return copyString("receive", 7);
    }
    else if (builtin->function == &shareChannelBuiltin) {
        return copyString("share", 5);
    }
    else if (builtin->function == &cpeekBuiltin) {
        return copyString("cpeek", 5);
    }
    else if (builtin->function == &makeSyncGroupBuiltin) {
        return copyString("make_syncgroup", 14);
    }
    return copyString("<builtin fn>", 12);
}
