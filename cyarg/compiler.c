#include "compiler.h"

#include <stdlib.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>

#include "common.h"
#include "parser.h"
#include "ast.h"
#include "chunk.h"
#include "memory.h"
#include "object.h"
#include "object_gc.h"
#include "object_gc_impl.h"
#include "yargobject.h"
#include "scanner.h"
#include "routine.h"
#include "packed_containers.h"
#include "yargstructtype.h"
#include "vm.h" // only for initstring

typedef struct Compiler Compiler;

#if DEBUG_GC_TEMP_TRACKING
void ccExit(Compiler *c, size_t entry, int ex);
#define CC_ENTRY size_t _cc_entry_ = current->context->stackTopIndex
#define CC_EXIT(EX) ccExit(current, _cc_entry_, EX)
#else
#define CC_ENTRY
#define CC_EXIT(EX) do {} while(0)
#endif

static void generateExpr(ObjExpr* expr);

typedef enum {
    TYPE_FUNCTION,
    TYPE_INITIALIZER,
    TYPE_METHOD,
    TYPE_SCRIPT
} FunctionType;

typedef struct {
    ObjString* name;
    int depth;
    bool isCaptured;
} Local;

typedef struct {
    uint8_t index;
    bool isLocal;
} Upvalue;

typedef struct Compiler {
    struct Compiler* enclosing;
    ObjRoutine* context;
    ObjFunction* function;
    FunctionType type;
    ObjStmt* recent;

    DynamicObjArray errors;
    bool panicMode;

    Local locals[UINT8_COUNT];
    int localCount;
    Upvalue upvalues[UINT8_COUNT];
    int scopeDepth;
} Compiler;

typedef struct ClassCompiler {
    struct ClassCompiler* enclosing;
    bool hasSuperclass;
} ClassCompiler;

static struct Compiler* current = NULL;
static ClassCompiler* currentClass = NULL;

static void initCompiler(Compiler* compiler, FunctionType type, ObjString* name, ObjRoutine* routine) {
    RS_ENTRY;
    TR_ENTRY;
    compiler->enclosing = current;
    compiler->context = routine;
    compiler->function = NULL;
    compiler->type = type;
    compiler->recent = NULL;
    initDynamicObjArray(&compiler->errors);
    compiler->panicMode = false;

    compiler->localCount = 0;
    compiler->scopeDepth = 0;

    // set the current compiler before we start adding new objects to it.
    current = compiler;

    compiler->function = newFunction();
    vm_object_owned(&compiler->function->obj);

    if (type != TYPE_SCRIPT) {
        current->function->fName = name;
    }

    Local* local = &current->locals[current->localCount++];
    local->name = NULL;
    local->depth = 0;
    local->isCaptured = false;
    if (type != TYPE_FUNCTION) {
        local->name = vm.thisString;
    } else {
        local->name = vm.emptyString;
    }
    vm_object_owned(&local->name->obj);
    TR_EXIT(0);
    RS_EXIT(0);
}

static void errorAt(const char* location, const char* message) {
    if (current->panicMode) return;

    current->panicMode = true;

    size_t bufferLength = DECIMAL_DIGITS_BOUND(int) + 13; // strlen("[line ] Error");
    if (location) bufferLength += strlen(location) + 5; // " at ''"
    if (message) bufferLength += strlen(message) + 2; // ": "
    bufferLength += 1; // for null terminator

    char* buffer = (char*)ALLOCATE(char, bufferLength);
    snprintf(buffer, bufferLength, "[line %d] Error", current->recent ? current->recent->line : 1);
    if (location) {
        strcat(buffer, " at '");
        strcat(buffer, location);
        strcat(buffer, "'");
    }

    if (message) {
        strcat(buffer, ": ");
        strcat(buffer, message);
    }

    ObjString* errorString = takeString(buffer, (int) bufferLength - 1);
    appendToDynamicObjArray(&current->errors, (Obj*)errorString);
    vm_object_owned(&errorString->obj);
}

static void errorAtValue(Value location, const char* message) {
    if (current->panicMode) return;

    ObjString* locationString = valueAsSourceString(location);
    push(current->context, STRING_VAL(locationString));
    vm_object_owned(&locationString->obj);
    errorAt(locationString->chars, message);
    pop1(current->context);
}


static void error(const char* message) {
    errorAt(NULL, message);
}

static Chunk* currentChunk() {
    return &current->function->chunk;
}

static void emitByte(uint8_t byte) {
    CC_ENTRY;
    writeChunk(currentChunk(), byte, current->recent ? current->recent->line : 1);
    CC_EXIT(0);
}

static void emitBytes(uint8_t byte1, uint8_t byte2) {
    CC_ENTRY;
    emitByte(byte1);
    emitByte(byte2);
    CC_EXIT(0);
}

static void emitLoop(int loopStart) {
    CC_ENTRY;
    emitByte(OP_LOOP);

    int offset = currentChunk()->count - loopStart + 2;
    if (offset > UINT16_MAX) error("Loop body too large.");

    emitByte((offset >> 8) & 0xff);
    emitByte(offset & 0xff);
    CC_EXIT(0);
}

static bool identifiersEqual(ObjString* a, ObjString* b) {
    CC_ENTRY;
    if (a->length != b->length) return false;
    bool result = memcmp(a->chars, b->chars, a->length) == 0;
    CC_EXIT(0);
    return result;
}

static int resolveLocal(Compiler* compiler, ObjString* name) {
    CC_ENTRY;
    for (int i = compiler->localCount - 1; i >= 0; i--) {
        Local* local = &compiler->locals[i];
        if (identifiersEqual(name, local->name)) {
            if (local->depth == -1) {
                errorAt(name->chars, "Can't read local variable in its own initializer.");
            }
            CC_EXIT(0);
            return i;
        }
    }

    CC_EXIT(0);
    return -1;
}

static void addLocal(ObjString* name) {
    CC_ENTRY;
    if (current->localCount == UINT8_COUNT) {
        errorAt(name->chars, "Too many local variables in function.");
        CC_EXIT(0);
        return;
    }

    Local* local = &current->locals[current->localCount++];
    local->name = name;
    local->depth = -1;
    local->isCaptured = false;
    CC_EXIT(0);
}

static int addUpvalue(Compiler* compiler, uint8_t index, bool isLocal, ObjString* name) {
    CC_ENTRY;
    int upvalueCount = compiler->function->upvalueCount;

    for (int i = 0; i < upvalueCount; i++) {
        Upvalue* upvalue = &compiler->upvalues[i];
        if (upvalue->index == index && upvalue->isLocal == isLocal) {
            CC_EXIT(0);
            return i;
        }
    }

    if (upvalueCount == UINT8_COUNT) {
        errorAt(name->chars, "Too many closure variables in function.");
        CC_EXIT(0);
        return 0;
    }

    compiler->upvalues[upvalueCount].isLocal = isLocal;
    compiler->upvalues[upvalueCount].index = index;
    CC_EXIT(0);
    return compiler->function->upvalueCount++;
}

static int resolveUpvalue(Compiler* compiler, ObjString* name) {
    CC_ENTRY;
    if (compiler->enclosing == NULL) return -1;

    int local = resolveLocal(compiler->enclosing, name);
    if (local != -1) {
        compiler->enclosing->locals[local].isCaptured = true;
        int i = addUpvalue(compiler, (uint8_t)local, true, name);
        CC_EXIT(0);
        return i;
    }

    int upvalue = resolveUpvalue(compiler->enclosing, name);
    if (upvalue != -1) {
        int i = addUpvalue(compiler, (uint8_t)upvalue, false, name);
        CC_EXIT(0);
        return i;
    }

    CC_EXIT(0);
    return -1;
}

static uint8_t makeConstant(Value value) {
    CC_ENTRY;

    int constant = addConstant(currentChunk(), value);
    if (constant > UINT8_MAX) {
        errorAtValue(value, "Too many constants in one chunk.");
        CC_EXIT(0);
        return 0;
    }

    CC_EXIT(0);
    return (uint8_t)constant;
}

#define UINT24_MAX 16777215
static void emitImmediateConstant(int32_t);
static void emitConstant(Value value) {
    CC_ENTRY;
    if (IS_ADDRESS(value)) {
        emitBytes(OP_CONSTANT, makeConstant(value));
    }
    else if (IS_DOUBLE(value)) {
        emitBytes(OP_CONSTANT, makeConstant(value));
    }
    else if (IS_INT(value)) {
        Int *i = AS_INT(value);
        if (int_is_range(i, -UINT24_MAX, UINT24_MAX) == INT_WITHIN) {
            int32_t v = int_to_i32(i);
            emitImmediateConstant(v);
        }
        else {
            emitBytes(OP_CONSTANT, makeConstant(value));
        }
    }
    else if (IS_STRING(value)) {
        emitBytes(OP_CONSTANT, makeConstant(value));
    }
    else {
        assert(!"unsupported type as constant");
    }
    CC_EXIT(0);
}

static void emitImmediateConstant(int32_t v) {
    CC_ENTRY;
    if (v >= -UINT8_MAX && v <= UINT8_MAX) {
        if (v < 0) {
            emitBytes(OP_IMMEDIATE_N8, (uint8_t) (-v));
        } else {
            emitBytes(OP_IMMEDIATE_P8, (uint8_t) v);
        }
    } else if (v >= -UINT16_MAX && v <= UINT16_MAX) {
        if (v < 0) {
            v = -v;
            emitBytes(OP_IMMEDIATE_N16, (uint8_t) (v % 256));
        } else {
            emitBytes(OP_IMMEDIATE_P16, (uint16_t) (v % 256));
        }
        emitByte((uint8_t) (v / 256));
    } else { // if (v >= -UINT24_MAX && v < UINT24_MAX)
        if (v < 0) {
            v = -v;
            emitBytes(OP_IMMEDIATE_N24, (uint8_t) (v % 256));
        } else {
            emitBytes(OP_IMMEDIATE_P24, (uint16_t) (v % 256));
        }
        emitBytes((uint8_t) ((v / 256) % 256), (uint8_t) (v / 65536));
    }
    CC_EXIT(0);
}

static void emitReturn() {
    CC_ENTRY;
    if (current->type == TYPE_INITIALIZER) {
        emitBytes(OP_GET_LOCAL, 0);
    } else {
        emitByte(OP_NIL);
    }

    emitByte(OP_RETURN);
    CC_EXIT(0);
}

static int emitJump(uint8_t instruction) {
    CC_ENTRY;
    emitByte(instruction);
    emitByte(0xff);
    emitByte(0xff);
    CC_EXIT(0);
    return currentChunk()->count - 2;
}

static void patchJump(int offset) {
    CC_ENTRY;
    // -2 to adjust for the bytecode for the jump offset itself.
    int jump = currentChunk()->count - offset - 2;

    if (jump > UINT16_MAX) {
        error("Too much code to jump over.");
    }

    currentChunk()->code[offset] = (jump >> 8) & 0xff;
    currentChunk()->code[offset + 1] = jump & 0xff;
    CC_EXIT(0);
}

static uint8_t identifierConstant(ObjString* name) {
    CC_ENTRY;
    uint8_t u = makeConstant(STRING_VAL(name));
    CC_EXIT(0);
    return u;
}

static void declareVariable(ObjString* name) {
    CC_ENTRY;
    if (current->scopeDepth == 0) {
        CC_EXIT(0);
        return;
    }    
    for (int i = current->localCount - 1; i >= 0; i--) {
        Local* local = &current->locals[i];
        if (local->depth != -1 && local->depth < current->scopeDepth) {
            break;
        }

        if (identifiersEqual(name, local->name)) {
            errorAt(name->chars, "Already a variable with this name in this scope.");
            CC_EXIT(0);
            return;
        }
    }

    addLocal(name);
    CC_EXIT(0);
}

static uint8_t parseVariable(ObjString* name) {
    CC_ENTRY;

    declareVariable(name);
    if (current->scopeDepth > 0) return 0;

    uint8_t u = identifierConstant(name);
    CC_EXIT(0);
    return u;
}

static void generateStmt(ObjStmt* stmt);

static void generateExprLogicalAnd(ObjExprOperation* bin) {
    CC_ENTRY;
    int endJump = emitJump(OP_JUMP_IF_FALSE);

    emitByte(OP_POP);
    generateExpr(bin->rhs);

    patchJump(endJump);
    CC_EXIT(0);
}

static void generateExprLogicalOr(ObjExprOperation* bin) {
    CC_ENTRY;
    int elseJump = emitJump(OP_JUMP_IF_FALSE);
    int endJump = emitJump(OP_JUMP);

    patchJump(elseJump);
    emitByte(OP_POP);

    generateExpr(bin->rhs);
    patchJump(endJump);
    CC_EXIT(0);
}

static void generateExprAssignable(ObjExprOperation* op) {
    CC_ENTRY;
    generateExpr(op->rhs);
    if (op->operation == EXPR_OP_DEREF_PTR
        && op->assignment == NULL) {
        emitByte(OP_DEREF_PTR);
    }
    else if (op->operation == EXPR_OP_DEREF_PTR) {
        generateExpr(op->assignment);
        emitByte(OP_SET_PTR_TARGET);
    }
    CC_EXIT(0);
}

static void generateArithOperation(ObjExprOperation* op) {    
    CC_ENTRY;
    generateExpr(op->rhs);

    switch (op->operation) {
        case EXPR_OP_EQUAL: emitByte(OP_EQUAL); break;
        case EXPR_OP_GREATER: emitByte(OP_GREATER); break;
        case EXPR_OP_RIGHT_SHIFT: emitByte(OP_RIGHT_SHIFT); break;
        case EXPR_OP_LESS: emitByte(OP_LESS); break;
        case EXPR_OP_LEFT_SHIFT: emitByte(OP_LEFT_SHIFT); break;
        case EXPR_OP_ADD: emitByte(OP_ADD); break;
        case EXPR_OP_SUBTRACT: emitByte(OP_SUBTRACT); break;
        case EXPR_OP_MULTIPLY: emitByte(OP_MULTIPLY); break;
        case EXPR_OP_DIVIDE: emitByte(OP_DIVIDE); break;
        case EXPR_OP_BIT_OR: emitByte(OP_BITOR); break;
        case EXPR_OP_BIT_AND: emitByte(OP_BITAND); break;
        case EXPR_OP_BIT_XOR: emitByte(OP_BITXOR); break;
        case EXPR_OP_MODULO: emitByte(OP_MODULO); break;
        case EXPR_OP_NOT_EQUAL: emitBytes(OP_EQUAL, OP_NOT); break;
        case EXPR_OP_GREATER_EQUAL: emitBytes(OP_LESS, OP_NOT); break;
        case EXPR_OP_LESS_EQUAL: emitBytes(OP_GREATER, OP_NOT); break;
        case EXPR_OP_NOT: emitByte(OP_NOT); break;
        case EXPR_OP_NEGATE: emitByte(OP_NEGATE); break;
        default: return; // unreachable
    }
    CC_EXIT(0);
}

static void generateExprOperation(ObjExprOperation* op) {
    CC_ENTRY;

    switch (op->operation) {
        case EXPR_OP_LOGICAL_AND: generateExprLogicalAnd(op); break;
        case EXPR_OP_LOGICAL_OR: generateExprLogicalOr(op); break;
        case EXPR_OP_DEREF_PTR: generateExprAssignable(op); break;
        default: generateArithOperation(op); break;
    }
    CC_EXIT(0);
}

static void generateExprGrouping(ObjExprGrouping* grp) {
    CC_ENTRY;
    generateExpr(grp->expression);
    CC_EXIT(0);
}

static void generateGetNamedVariable(ObjString* name) {
    CC_ENTRY;
    uint8_t getOp;
    int arg = resolveLocal(current, name);
    if (arg != -1) {
        getOp = OP_GET_LOCAL;
    } else if ((arg = resolveUpvalue(current, name)) != -1) {
        getOp = OP_GET_UPVALUE;
    } else {
        arg = identifierConstant(name);
        getOp = OP_GET_GLOBAL;
    }
    
    emitBytes(getOp, (uint8_t)arg);
    CC_EXIT(0);
}

// pass the value at the top of the stack by value, for call sites
// and initialisation. Note that some call sites for builtins 
// may not expect by Value, typically because they don't attempt
// to modify their arguments.
static void generateByValueExpression(ObjExpr* expr, bool byValueExpected) {
    CC_ENTRY;
    bool byValueRequired = byValueExpected;

    // OP_VALUE_BY_VALUE will ensure an expression is passed by value
    // we can avoid emitting it when we know the expression will 
    // be passed by value due to it's implementation.
    if (isNilExpr(expr)) {
        byValueRequired = false;
    } else if (expr->obj.type == OBJ_EXPR_VALUE_LITERAL) {
        ObjExprValueLiteral* lit = (ObjExprValueLiteral*)expr;
        if (IS_BOOL(lit->value)) {
            byValueRequired = false;
        } else if (IS_ADDRESS(lit->value)) {
            byValueRequired = false;
        } else if (IS_STRING(lit->value)) {
            byValueRequired = false;
        } else if (IS_DOUBLE(lit->value)) {
            byValueRequired = false;

        // todo: review pass-by-value requirements for ints.
        //       ints probably don't need op_value_by_value, 
        //       but the current vm implementation assumes they do
        //       due to their introduction before OP_VALUE_BY_VALUE
        //       existed.
        } else if (IS_SMALL_INT(lit->value)) {
            byValueRequired = false;
        } else if (IS_INT(lit->value)) {
            byValueRequired = !AS_INT(lit->value)->literal_;
        }
    }
    generateExpr(expr);
    if (byValueRequired) {
        emitByte(OP_VALUE_BY_VALUE);
    }
    CC_EXIT(0);
}

static void generateExprNamedVariable(ObjExprNamedVariable* var) {
    CC_ENTRY;
    if (identifiersEqual(vm.thisString, var->name) && currentClass == NULL) {
        errorAt("this", "Can't use 'this' outside of a class.");
        CC_EXIT(0);
        return;
    }

    uint8_t getOp, setOp;
    int arg = resolveLocal(current, var->name);
    if (arg != -1) {
        getOp = OP_GET_LOCAL;
        setOp = OP_SET_LOCAL;
//        printf("L%s %d %s:%s\n", (var->assignment ? "S" : "G"), arg, (current->function->fName ? current->function->fName->chars : ""), var->name->chars);
    } else if ((arg = resolveUpvalue(current, var->name)) != -1) {
        getOp = OP_GET_UPVALUE;
        setOp = OP_SET_UPVALUE;
//        printf("U%s %d %s:%s\n", (var->assignment ? "S" : "G"), arg, (current->function->fName ? current->function->fName->chars : ""), var->name->chars);
    } else {
        arg = identifierConstant(var->name);
        getOp = OP_GET_GLOBAL;
        setOp = OP_SET_GLOBAL;
//        printf("G%s %d %s:%s\n", (var->assignment ? "S" : "G"), arg, (current->function->fName ? current->function->fName->chars : ""), var->name->chars);
    }
    
    if (var->assignment) {
        generateByValueExpression(var->assignment, true);
        emitBytes(setOp, (uint8_t)arg);
    } else {
        emitBytes(getOp, (uint8_t)arg);
    }
    CC_EXIT(0);
}

static void generateExprValueLiteral(ObjExprValueLiteral* lit) {
    CC_ENTRY;
    if (IS_NIL(lit->value)) {
        emitByte(OP_NIL);
    } else if (IS_BOOL(lit->value)) {
        emitByte(AS_BOOL(lit->value) ? OP_TRUE : OP_FALSE);
    } else if (IS_ADDRESS(lit->value)) {
        emitConstant(lit->value);
    } else if (IS_STRING(lit->value)) {
        emitConstant(lit->value);
    } else if (IS_DOUBLE(lit->value)) {
        emitConstant(lit->value);
    } else if (IS_INT(lit->value)) {
        emitConstant(lit->value);
    }
    CC_EXIT(0);
}

static void generateCallExprs(DynamicObjArray* args, bool byValue) {
    CC_ENTRY;
    for (int i = 0; i < args->objectCount; i++) {
        generateByValueExpression((ObjExpr*)args->objects[i], byValue);
    } 
    CC_EXIT(0);
}

static void generateExprCall(ObjExprCall* call) {
    CC_ENTRY;
    generateCallExprs(&call->arguments, true);
    emitBytes(OP_CALL, call->arguments.objectCount);
    CC_EXIT(0);
}

static BuiltinFn builtinExprToBuiltinFn(ExprBuiltin bfn) {
    CC_ENTRY;
    BuiltinFn bfnResult;
    switch(bfn) {
        case EXPR_BUILTIN_READ_YARG_SOURCE: bfnResult = BUILTIN_READ_YARG_SOURCE; break;
        case EXPR_BUILTIN_READ_XIP_FILE: bfnResult = BUILTIN_READ_XIP_FILE; break;
        case EXPR_BUILTIN_COMPILE: bfnResult = BUILTIN_COMPILE; break;
        case EXPR_BUILTIN_MAKE_ROUTINE: bfnResult = BUILTIN_MAKE_ROUTINE; break;
        case EXPR_BUILTIN_MAKE_CHANNEL: bfnResult = BUILTIN_MAKE_CHANNEL; break;
        case EXPR_BUILTIN_MAKE_SYNCGROUP: bfnResult = BUILTIN_MAKE_SYNCGROUP; break;
        case EXPR_BUILTIN_RESUME: bfnResult = BUILTIN_RESUME; break;
        case EXPR_BUILTIN_START: bfnResult = BUILTIN_START; break;
        case EXPR_BUILTIN_RECEIVE: bfnResult = BUILTIN_RECEIVE; break;
        case EXPR_BUILTIN_SEND: bfnResult = BUILTIN_SEND; break;
        case EXPR_BUILTIN_CPEEK: bfnResult = BUILTIN_CPEEK; break;
        case EXPR_BUILTIN_SHARE: bfnResult = BUILTIN_SHARE; break;
        case EXPR_BUILTIN_PEEK: bfnResult = BUILTIN_PEEK; break;
        case EXPR_BUILTIN_LEN: bfnResult = BUILTIN_LEN; break;
        case EXPR_BUILTIN_PIN: bfnResult = BUILTIN_PIN; break;
        case EXPR_BUILTIN_NEW: bfnResult = BUILTIN_NEW; break;
        case EXPR_BUILTIN_INT8: bfnResult = BUILTIN_INT8; break;
        case EXPR_BUILTIN_UINT8: bfnResult = BUILTIN_UINT8; break;
        case EXPR_BUILTIN_INT16: bfnResult = BUILTIN_INT16; break;
        case EXPR_BUILTIN_UINT16: bfnResult = BUILTIN_UINT16; break;
        case EXPR_BUILTIN_INT32: bfnResult = BUILTIN_INT32; break;
        case EXPR_BUILTIN_UINT32: bfnResult = BUILTIN_UINT32; break;
        case EXPR_BUILTIN_INT64: bfnResult = BUILTIN_INT64; break;
        case EXPR_BUILTIN_UINT64: bfnResult = BUILTIN_UINT64; break;
        case EXPR_BUILTIN_TS_SET: bfnResult = BUILTIN_TS_SET; break;
        case EXPR_BUILTIN_TS_READ: bfnResult = BUILTIN_TS_READ; break;
        case EXPR_BUILTIN_TS_WRITE: bfnResult = BUILTIN_TS_WRITE; break;
        case EXPR_BUILTIN_TS_INTERRUPT: bfnResult = BUILTIN_TS_INTERRUPT; break;
        case EXPR_BUILTIN_TS_SYNC: bfnResult = BUILTIN_TS_SYNC; break;
        case EXPR_BUILTIN_INT: bfnResult = BUILTIN_INT; break;
        case EXPR_BUILTIN_MFLOAT64: bfnResult = BUILTIN_MFLOAT64; break;
        case EXPR_BUILTIN_STRING: bfnResult = BUILTIN_STRING; break;
        case EXPR_BUILTIN_LOAD: bfnResult = BUILTIN_LOAD; break;
        default:
            error("Unknown builtin expression.");
            CC_EXIT(0);
            return 0;
    }
    CC_EXIT(0);
    return bfnResult;
}

static void generateExprCallBuiltin(ObjExprCallBuiltin* call) {
    CC_ENTRY;
    switch (call->callee->builtin) {
        case EXPR_BUILTIN_LEN:
            if (call->arguments.objectCount != 1) {
                errorAt("len", "len expects exactly one argument.");
                return;
            }
            generateCallExprs(&call->arguments, false);
            emitByte(OP_LEN);
            break;
        default: {
            bool byValue = true;
            switch (call->callee->builtin) {
                case EXPR_BUILTIN_LEN:
                case EXPR_BUILTIN_INT:
                case EXPR_BUILTIN_MFLOAT64:
                case EXPR_BUILTIN_PIN:
                case EXPR_BUILTIN_INT8:
                case EXPR_BUILTIN_UINT8:
                case EXPR_BUILTIN_INT16:
                case EXPR_BUILTIN_UINT16:
                case EXPR_BUILTIN_INT32:
                case EXPR_BUILTIN_UINT32:
                case EXPR_BUILTIN_INT64:
                case EXPR_BUILTIN_UINT64:
                case EXPR_BUILTIN_STRING:
                    byValue = false;
                    break;
                default:
                    byValue = true;
                    break;
            }
            generateCallExprs(&call->arguments, byValue);
            emitByte(OP_CALL_BUILTIN);
            emitByte(builtinExprToBuiltinFn(call->callee->builtin));
            emitByte(call->arguments.objectCount);
            break;
        }
    }
    CC_EXIT(0);
}

static void generateExprCollectionInit(ObjExprCollectionInitializer* collection) {
    CC_ENTRY;

    emitByte(OP_NIL);
    if (collection->isMap) {
        emitBytes(OP_TYPE_LITERAL, TYPE_LITERAL_STRING);
    } else {
        generateExpr(collection->cardinality);
    }
    emitByte(OP_TYPE_INDEXED_COLLECTION);
    emitByte(OP_CALL_BUILTIN);
    emitByte(BUILTIN_NEW);
    emitByte(1);
 
    for (int i = 0; i < collection->initializers.objectCount; i++) {
        Obj* item_or_pair = collection->initializers.objects[i];
        if (item_or_pair->type == OBJ_EXPR_PAIR) {
            ObjExprPair* pair = (ObjExprPair*)item_or_pair;
            generateExpr(pair->a);
            generateExpr(pair->b);
            emitByte(OP_SET_ELEMENT);
        } else {
            ObjExpr* element = (ObjExpr*)newExprNumberFromCint(current->context, i);
            push(current->context, IMPL_OBJ_VAL((Obj*)element));
            generateExpr(element);
            vm_object_owned(&element->obj);
            generateExpr((ObjExpr*)item_or_pair);
            emitByte(OP_SET_ELEMENT);
            pop1(current->context);
        }
    }
    CC_EXIT(0);
}

static void generateExprCollectionElement(ObjExprCollectionElement* collection) {
    CC_ENTRY;

    generateExpr(collection->element);

    if (collection->assignment) {
        generateExpr(collection->assignment);
        emitByte(OP_SET_ELEMENT);
    } else {
        emitByte(OP_ELEMENT);
    }
    CC_EXIT(0);
}

static void generateExprBuiltin(ObjExprBuiltin* fn) {
    CC_ENTRY;
    if (!fn->calledImmediately) {
        emitBytes(OP_GET_BUILTIN, builtinExprToBuiltinFn(fn->builtin));
    }
    CC_EXIT(0);
}

static void generateExprDot(ObjExprDot* dot) {
    CC_ENTRY;
    uint8_t name = identifierConstant(dot->name);

    if (dot->offset) {
        generateExpr(dot->offset);
        emitByte(OP_ADD);
    } else if (dot->assignment) {
        generateExpr(dot->assignment);
        emitBytes(OP_SET_PROPERTY, name);
    } else if (dot->call) {
        generateCallExprs(&dot->call->arguments, true);
        emitBytes(OP_INVOKE, name);
        emitByte(dot->call->arguments.objectCount);
    } else {
        emitBytes(OP_GET_PROPERTY, name);
    }
    CC_EXIT(0);
}

static void generateExprSuper(ObjExprSuper* super) {
    CC_ENTRY;
    if (currentClass == NULL) {
        errorAt("super", "Can't use 'super' outside of a class.");
    } else if (!currentClass->hasSuperclass) {
        errorAt("super", "Can't use 'super' in a class with no superclass.");
    }
    uint8_t name = identifierConstant(super->name);

    generateGetNamedVariable(vm.thisString);
    if (super->call) {
        generateCallExprs(&super->call->arguments, true);
        generateGetNamedVariable(vm.superString);
        emitBytes(OP_SUPER_INVOKE, name);
        emitByte(super->call->arguments.objectCount);
    } else {
        generateGetNamedVariable(vm.superString);
        emitBytes(OP_GET_SUPER, name);
    }

    CC_EXIT(0);
}

static void generateExprType(ObjExprTypeLiteral* type) {
    CC_ENTRY;
    switch (type->type) {
        case EXPR_TYPE_LITERAL_BOOL: emitBytes(OP_TYPE_LITERAL, TYPE_LITERAL_BOOL); return;
        case EXPR_TYPE_LITERAL_INT8: emitBytes(OP_TYPE_LITERAL, TYPE_LITERAL_INT8); return;
        case EXPR_TYPE_LITERAL_UINT8: emitBytes(OP_TYPE_LITERAL, TYPE_LITERAL_UINT8); return;
        case EXPR_TYPE_LITERAL_INT16: emitBytes(OP_TYPE_LITERAL, TYPE_LITERAL_INT16); return;
        case EXPR_TYPE_LITERAL_UINT16: emitBytes(OP_TYPE_LITERAL, TYPE_LITERAL_UINT16); return;
        case EXPR_TYPE_LITERAL_INT32: emitBytes(OP_TYPE_LITERAL, TYPE_LITERAL_INT32); return;
        case EXPR_TYPE_LITERAL_MFLOAT64: emitBytes(OP_TYPE_LITERAL, TYPE_LITERAL_MACHINE_FLOAT64); return;
        case EXPR_TYPE_LITERAL_UINT32: emitBytes(OP_TYPE_LITERAL, TYPE_LITERAL_UINT32); return;
        case EXPR_TYPE_LITERAL_INT64: emitBytes(OP_TYPE_LITERAL, TYPE_LITERAL_INT64); return;
        case EXPR_TYPE_LITERAL_UINT64: emitBytes(OP_TYPE_LITERAL, TYPE_LITERAL_UINT64); return;
        case EXPR_TYPE_LITERAL_STRING: emitBytes(OP_TYPE_LITERAL, TYPE_LITERAL_STRING); return;
        case EXPR_TYPE_LITERAL_INT: emitBytes(OP_TYPE_LITERAL, TYPE_LITERAL_INT); return;
        default: return; // unreachable.
    }
    CC_EXIT(0);
}

static void generateExprTypeStruct(ObjExprTypeStruct* struct_) {
    CC_ENTRY;
    for (int i = struct_->fieldsByIndex.count - 1; i >= 0; i--) {
        Value field = struct_->fieldsByIndex.values[i];
        generateStmt((ObjStmt*)AS_OBJ(field));
    }
    size_t fieldCount = struct_->fieldsByIndex.count;
    if (fieldCount > UINT8_MAX) {
        error("Can't have more than 256 fields.");
    }
    emitBytes(OP_TYPE_STRUCT, (uint8_t)fieldCount);
    CC_EXIT(0);
}

static void generateExprTypeIndexedCollection(ObjExprTypeIndexedCollection* collectionType) {
    CC_ENTRY;
    if (!collectionType->indexing) {
        error("Indexed collection type must have an indexing expression.");
    }
    generateExpr(collectionType->indexing);
    emitByte(OP_TYPE_INDEXED_COLLECTION);
    CC_EXIT(0);
}

static void generateExprElt(ObjExpr* expr) {
    CC_ENTRY;

    switch (expr->obj.type) {
        case OBJ_EXPR_OPERATION: {
            ObjExprOperation* op = (ObjExprOperation*)expr;
            generateExprOperation(op);
            break;
        }
        case OBJ_EXPR_GROUPING: {
            ObjExprGrouping* grp = (ObjExprGrouping*)expr;
            generateExprGrouping(grp);
            break;
        }
        case OBJ_EXPR_NAMEDVARIABLE: {
            ObjExprNamedVariable* var = (ObjExprNamedVariable*)expr;
            generateExprNamedVariable(var);
            break;
        }
        case OBJ_EXPR_VALUE_LITERAL: {
            ObjExprValueLiteral* lit = (ObjExprValueLiteral*)expr;
            generateExprValueLiteral(lit);
            break;
        }
        case OBJ_EXPR_CALL_BUILTIN: {
            ObjExprCallBuiltin* call = (ObjExprCallBuiltin*)expr;
            generateExprCallBuiltin(call);
            break;
        }
        case OBJ_EXPR_CALL: {
            ObjExprCall* call = (ObjExprCall*)expr;
            generateExprCall(call);
            break;
        }
        case OBJ_EXPR_COLLECTION_INITIALIZER: {
            ObjExprCollectionInitializer* collection = (ObjExprCollectionInitializer*)expr;
            generateExprCollectionInit(collection);
            break;
        }
        case OBJ_EXPR_COLLECTION_ELEMENT: {
            ObjExprCollectionElement* collection = (ObjExprCollectionElement*)expr;
            generateExprCollectionElement(collection);
            break;
        }
        case OBJ_EXPR_BUILTIN: {
            ObjExprBuiltin* fn = (ObjExprBuiltin*)expr;
            generateExprBuiltin(fn);
            break;
        }
        case OBJ_EXPR_DOT: {
            ObjExprDot* dot = (ObjExprDot*)expr;
            generateExprDot(dot);
            break;
        }
        case OBJ_EXPR_SUPER: {
            ObjExprSuper* super = (ObjExprSuper*)expr;
            generateExprSuper(super);
            break;
        }
        case OBJ_EXPR_TYPE: {
            ObjExprTypeLiteral* t = (ObjExprTypeLiteral*)expr;
            generateExprType(t);
            break;
        }
        case OBJ_EXPR_TYPE_STRUCT: {
            ObjExprTypeStruct* t = (ObjExprTypeStruct*)expr;
            generateExprTypeStruct(t);
            break;
        }
        case OBJ_EXPR_TYPE_INDEXED_COLLECTION: {
            ObjExprTypeIndexedCollection* a = (ObjExprTypeIndexedCollection*)expr;
            generateExprTypeIndexedCollection(a);
            break;
        }
        default:
            CC_EXIT(0);
            return; // unexpected
    }
    CC_EXIT(0);
}

static void generateExpr(ObjExpr* expr) {
    CC_ENTRY;

    while (expr != NULL) {
        generateExprElt(expr);
        expr = expr->nextExpr;
    }
    CC_EXIT(0);
}

static void markInitialized() {
    CC_ENTRY;
    if (current->scopeDepth == 0) {
        CC_EXIT(0);
        return;
    }
    current->locals[current->localCount - 1].depth = current->scopeDepth;
    CC_EXIT(0);
}

static void defineVariable(uint8_t global) {
    CC_ENTRY;
    if (current->scopeDepth > 0) {
        markInitialized();
        CC_EXIT(0);
        return;
    }

    emitBytes(OP_DEFINE_GLOBAL, global);
    CC_EXIT(0);
}

static void generateStmtPoke(ObjStmtPoke* stmt) {
    CC_ENTRY;
    generateExpr(stmt->assignment);
    generateExpr(stmt->location);
    if (stmt->offset) {
        generateExpr(stmt->offset);
        emitByte(OP_ADD);
    }
    emitByte(OP_POKE);
    CC_EXIT(0);
}

static void generateVarDeclaration(ObjStmtVarDeclaration* decl) {
    CC_ENTRY;
    uint8_t global = parseVariable(decl->name);

    if (decl->type == NULL && decl->initialiser == NULL) {
        emitByte(OP_NIL);
    } else if (decl->type && decl->initialiser == NULL) {
        generateExpr(decl->type);
        emitByte(OP_INITIALISE_DEFAULT);
    } else if (decl->type == NULL && decl->initialiser) {
        generateByValueExpression(decl->initialiser, true);
    } else {
        assert(decl->type && decl->initialiser);
        generateExpr(decl->type);
        generateByValueExpression(decl->initialiser, true);
        emitByte(OP_INITIALISE);
    }

    defineVariable(global);
    CC_EXIT(0);
}

static void generatePlaceDeclaration(ObjStmtPlaceDeclaration* decl) {
    CC_ENTRY;

    for (int i = 0; i < decl->aliases.objectCount; i++) {
        ObjPlaceAlias* alias = (ObjPlaceAlias*) decl->aliases.objects[i];
        generateExpr(decl->type);

        generateExpr(alias->location);
        emitByte(OP_PLACE);
        
        uint8_t global = parseVariable(alias->name);
        defineVariable(global);

    }
    CC_EXIT(0);
}

static void beginScope() {
    CC_ENTRY;
    current->scopeDepth++;
    CC_EXIT(0);
}

static void endScope() {
    CC_ENTRY;
    current->scopeDepth--;

    while (current->localCount > 0 &&
           current->locals[current->localCount - 1].depth > current->scopeDepth) {
        if (current->locals[current->localCount - 1].isCaptured) {
            emitByte(OP_CLOSE_UPVALUE);
        } else {
            emitByte(OP_POP);
        }
        current->localCount--;
    }
    CC_EXIT(0);
}

static void generate(ObjStmt* stmt);
static ObjFunction* endCompiler();

static void generateStmtBlock(ObjStmtBlock* block) {
    CC_ENTRY;
    beginScope();
    generate(block->statements);
    endScope();
    CC_EXIT(0);
}

static void generateStmtIf(ObjStmtIf* ctrl) {
    CC_ENTRY;
    generateExpr(ctrl->test);
    int thenJump = emitJump(OP_JUMP_IF_FALSE);
    emitByte(OP_POP);
    generate(ctrl->ifStmt);

    int elseJump = emitJump(OP_JUMP);

    patchJump(thenJump);
    emitByte(OP_POP);
    if (ctrl->elseStmt) {
        generate(ctrl->elseStmt);
    }
    patchJump(elseJump);
    CC_EXIT(0);
}

static void generateFunction(FunctionType type, ObjStmtFunDeclaration* decl) {
    CC_ENTRY;
    Compiler compiler;
    assert(current->context != NULL);
    initCompiler(&compiler, type, decl->name, current->context);
    beginScope();

    for (int i = 0; i < decl->parameters.objectCount; i++) {
        uint8_t constant = parseVariable(((ObjExprNamedVariable*)decl->parameters.objects[i])->name);
        defineVariable(constant);
    }

    generate(decl->body);

    assert(current->enclosing != NULL);

    ObjFunction* function = endCompiler();
    function->arity = decl->parameters.objectCount;
    emitBytes(OP_CLOSURE, makeConstant(FUNCTION_VAL(function)));

    for (int i = 0; i < function->upvalueCount; i++) {
        emitByte(compiler.upvalues[i].isLocal ? 1 : 0);
        emitByte(compiler.upvalues[i].index);
    }
    CC_EXIT(0);
}

static void generateStmtFunDeclaration(ObjStmtFunDeclaration* decl) {
    CC_ENTRY;

    uint8_t global = parseVariable(decl->name);
    markInitialized();

    generateFunction(TYPE_FUNCTION, decl);

    defineVariable(global);
    CC_EXIT(0);
}

static void generateStmtWhile(ObjStmtWhile* loop) {
    CC_ENTRY;
    int loopStart = currentChunk()->count;
    generateExpr(loop->test);

    int exitJump = emitJump(OP_JUMP_IF_FALSE);
    emitByte(OP_POP);
    generate(loop->loop);
    emitLoop(loopStart);

    patchJump(exitJump);
    emitByte(OP_POP);
    CC_EXIT(0);
}

static void generateStmtYield(ObjStmtExpression* stmt) {
    CC_ENTRY;
    if (current->type == TYPE_SCRIPT) {
        errorAt("yield", "Can't yield from top-level code.");
    }

    if (!stmt->expression) {
        emitBytes(OP_NIL, OP_YIELD);
    } else {
        if (current->type == TYPE_INITIALIZER) {
            errorAt("yield", "Can't yield a value from an initializer.");
        }

        generateExpr(stmt->expression);
        emitByte(OP_YIELD);
    }
    CC_EXIT(0);
}

static void generateStmtReturn(ObjStmtExpression* stmt) {
    CC_ENTRY;
    if (current->type == TYPE_SCRIPT) {
        errorAt("return", "Can't return from top-level code.");
    }
    
    if (!stmt->expression) {
        emitReturn();
    } else {
        if (current->type == TYPE_INITIALIZER) {
            errorAt("return", "Can't return a value from an initializer.");
        }

        generateExpr(stmt->expression);
        emitByte(OP_RETURN);
    }
    CC_EXIT(0);
}

static void generateStmtFor(ObjStmtFor* loop) {
    CC_ENTRY;
    beginScope();
    if (loop->initializer) {
        generate(loop->initializer);
    }

    int loopStart = currentChunk()->count;
    int exitJump = -1;
    if (loop->condition) {
        generateExpr(loop->condition);

        // Jump out of the loop if the condition is false.
        exitJump = emitJump(OP_JUMP_IF_FALSE);
        emitByte(OP_POP); // Condition.
    }

    if (loop->loopExpression) {

        int bodyJump = emitJump(OP_JUMP);
        int incrementStart = currentChunk()->count;
        generateExpr(loop->loopExpression);
        emitByte(OP_POP);

        emitLoop(loopStart);
        loopStart = incrementStart;
        patchJump(bodyJump);
    }

    generate(loop->body);
    
    emitLoop(loopStart);

    if (exitJump != -1) {
        patchJump(exitJump);
        emitByte(OP_POP);
    }

    endScope();    
    CC_EXIT(0);
}

static void generateStmtMethodDeclaration(ObjStmtFunDeclaration* method) {
    CC_ENTRY;
    uint8_t constant = identifierConstant(method->name);

    FunctionType type = TYPE_METHOD;
    if (identifiersEqual(method->name, vm.initString)) {
        type = TYPE_INITIALIZER;
    }
    
    generateFunction(type, method);

    emitBytes(OP_METHOD, constant);
    CC_EXIT(0);
}

static void generateStmtClassDeclaration(ObjStmtClassDeclaration* decl) {
    CC_ENTRY;
    uint8_t nameConstant = identifierConstant(decl->name);
    declareVariable(decl->name);

    emitBytes(OP_CLASS, nameConstant);
    defineVariable(nameConstant);

    ClassCompiler classCompiler;
    classCompiler.hasSuperclass = false;
    classCompiler.enclosing = currentClass;
    currentClass = &classCompiler;

    if (decl->superclass) {
        generateGetNamedVariable(((ObjExprNamedVariable*)decl->superclass)->name);

        beginScope();
        addLocal(vm.superString);
        defineVariable(0);

        generateGetNamedVariable(decl->name);
        emitByte(OP_INHERIT);
        classCompiler.hasSuperclass = true;
    }

    // Make the class name conveniently available on the stack for method definition.
    generateGetNamedVariable(decl->name);
    for (int i = 0; i < decl->methods.objectCount; i++) {
        generateStmtMethodDeclaration((ObjStmtFunDeclaration*)decl->methods.objects[i]);
    }
    emitByte(OP_POP);

    if (classCompiler.hasSuperclass) {
        endScope();
    }

    currentClass = currentClass->enclosing;    
    CC_EXIT(0);
}

static void generateStmtFieldDeclaration(ObjStmtFieldDeclaration* stmt) {
    CC_ENTRY;
    generateExpr(stmt->type);
    generateExpr(stmt->offset);
    emitBytes(OP_CONSTANT, makeConstant(STRING_VAL(stmt->name)));
    CC_EXIT(0);
}

static void generateStmt(ObjStmt* stmt) {
    CC_ENTRY;
    TR_ENTRY;
#ifndef COMPILE_EXCLUDE_LINE_NUMBERS
    if (current->function->chunk.numLines == 0 ||
        current->function->chunk.lines[current->function->chunk.numLines - 1].line != stmt->line) {
        if (current->function->chunk.numLines == current->function->chunk.lineCapacity) {
            int newCapacity = current->function->chunk.lineCapacity + 16;
            current->function->chunk.lineCapacity = newCapacity;
            current->function->chunk.lines = GROW_ARRAY(ChunkSource, current->function->chunk.lines, newCapacity);
        }
        current->function->chunk.lines[current->function->chunk.numLines++] = (ChunkSource){current->function->chunk.count, stmt->line};
    }
#endif
    current->panicMode = false;
    current->recent = stmt;
    switch (stmt->obj.type) {
        case OBJ_STMT_EXPRESSION:
            generateExpr(((ObjStmtExpression*)stmt)->expression);
            emitByte(OP_POP);
        CC_EXIT(0);
        TR_EXIT(0);
            break;
        case OBJ_STMT_PRINT:
            generateExpr(((ObjStmtExpression*)stmt)->expression);
            emitByte(OP_PRINT);
        CC_EXIT(0);
        TR_EXIT(0);
            break;
        case OBJ_STMT_ERROR:
            generateExpr(((ObjStmtExpression*)stmt)->expression);
            emitByte(OP_ERROR);
        CC_EXIT(0);
        TR_EXIT(0);
            break;
        case OBJ_STMT_POKE:
            generateStmtPoke((ObjStmtPoke*)stmt);
        CC_EXIT(0);
        TR_EXIT(0);
            break;
        case OBJ_STMT_VARDECLARATION:
            generateVarDeclaration((ObjStmtVarDeclaration*)stmt);
        CC_EXIT(0);
        TR_EXIT(0);
            break;
        case OBJ_STMT_PLACEDECLARATION:
            generatePlaceDeclaration((ObjStmtPlaceDeclaration*)stmt);
        CC_EXIT(0);
        TR_EXIT(0);
            break;
        case OBJ_STMT_BLOCK:
            generateStmtBlock((ObjStmtBlock*)stmt);
        CC_EXIT(0);
        TR_EXIT(0);
            break;
        case OBJ_STMT_IF:
            generateStmtIf((ObjStmtIf*)stmt);
        CC_EXIT(0);
        TR_EXIT(0);
            break;
        case OBJ_STMT_FUNDECLARATION:
            generateStmtFunDeclaration((ObjStmtFunDeclaration*)stmt);
        CC_EXIT(0);
        TR_EXIT(0);
            break;
        case OBJ_STMT_WHILE:
            generateStmtWhile((ObjStmtWhile*)stmt);
        CC_EXIT(0);
        TR_EXIT(0);
            break;
        case OBJ_STMT_YIELD:
            generateStmtYield((ObjStmtExpression*)stmt);
        CC_EXIT(0);
        TR_EXIT(0);
            break;
        case OBJ_STMT_RETURN:
            generateStmtReturn((ObjStmtExpression*)stmt);
        CC_EXIT(0);
        TR_EXIT(0);
            break;
        case OBJ_STMT_FOR:
            generateStmtFor((ObjStmtFor*)stmt);
        CC_EXIT(0);
        TR_EXIT(0);
            break;
        case OBJ_STMT_CLASSDECLARATION:
            generateStmtClassDeclaration((ObjStmtClassDeclaration*)stmt);
        CC_EXIT(0);
        TR_EXIT(0);
            break;
        case OBJ_STMT_FIELDDECLARATION:
            generateStmtFieldDeclaration((ObjStmtFieldDeclaration*)stmt);
        CC_EXIT(0);
        TR_EXIT(0);
            break;
        default:
            break; // Unexpected
    }
    TR_EXIT(0);
    CC_EXIT(0);
}

static void generate(ObjStmt* stmt) {
    CC_ENTRY;
    TR_ENTRY;
    while (stmt != NULL) {
        generateStmt(stmt);
        stmt = stmt->nextStmt;
    }
    TR_EXIT(0);
    CC_EXIT(0);
}

static ObjFunction* endCompiler() {
    CC_ENTRY;
    emitReturn();
    CC_EXIT(0);
    // now we change current, so CC_ENTRY/EXIT no longer work.
    
    current->context = NULL;
    current->recent = NULL;
    ObjFunction* function = current->function;

    if (current->errors.objectCount > 0 && current->enclosing) {
        for (int i = 0; i < current->errors.objectCount; i++) {
            appendToDynamicObjArray(&current->enclosing->errors, current->errors.objects[i]);
        }
    }
    freeDynamicObjArray(&current->errors);

    current = current->enclosing;
    return function;
}

Value compile(ObjRoutine* routine) {
    RS_ENTRY;
    TR_ENTRY;
    Value source = peek(routine, 0);
    ObjScanner* scanner = newScanner(AS_STRING(source));
    push(routine, IMPL_OBJ_VAL((Obj*)scanner));
    vm_object_owned((Obj *)scanner);

    ObjAst* ast = newObjAst();
    push(routine, IMPL_OBJ_VAL((Obj*)ast));
    vm_object_owned(&ast->obj);

    ObjParser* parser = newParser(routine, ast, scanner);
    push(routine, IMPL_OBJ_VAL((Obj*)parser));
    vm_object_owned((Obj *)parser);

    Compiler compiler;
    initCompiler(&compiler, TYPE_SCRIPT, NULL, routine);

    Value parseErrors = parse(routine);
    if (IS_NIL(parseErrors)) {
        generate(ast->statements);
    }

    Value errors = duplicateAsValueArray(&compiler.errors);
    push(routine, errors);
    vm_value_owned(&errors);

    ObjFunction* function = endCompiler();
    push(routine, FUNCTION_VAL(function));

    Value result = allocValueStructPair("errors", "result");
    push(routine, result);
    vm_value_owned(&result);

    if (!IS_NIL(parseErrors)) {
        setStructField(result, 0, parseErrors);
        setStructField(result, 1, NIL_VAL);
    } else if (!IS_NIL(errors)) {
        setStructField(result, 0, errors);
        setStructField(result, 1, NIL_VAL);
    } else {
        setStructField(result, 0, NIL_VAL);
        setStructField(result, 1, FUNCTION_VAL(function));
    }

    popNBehindTop(routine, 5); // function, errors, parser, ast, scanner

    TR_EXIT(0);
    RS_EXIT(1);
    return result;
}

void markCompilerRoots() {
    Compiler* compiler = current;
    while (compiler != NULL) {
        markObject((Obj*)compiler->function);
        markObject((Obj*)compiler->context);
        markObject((Obj*)compiler->recent);
        markDynamicObjArray(&compiler->errors);

        for (int i = 0; i < compiler->localCount; i++) {
            markObject((Obj*)compiler->locals[i].name);
        }

        compiler = compiler->enclosing;
    }
}

void ccExit(Compiler *c, size_t entry, int ex) {
    if (c->context->stackTopIndex != entry + ex) {
        entry=entry;
    }
}
