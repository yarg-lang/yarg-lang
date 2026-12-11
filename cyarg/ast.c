#include "ast.h"

#include <stdlib.h>
#include <stdio.h>
#include <inttypes.h>
#include <assert.h>

#include "memory.h"
#include "object.h"
#include "object_gc.h"
#include "big-int/big-int.h"
#include "yargobject.h"
#include "routine.h"

#include "debug.h"

ObjAst* newObjAst() {
    TR_ENTRY;
    ObjAst* ast = ALLOCATE_OBJ(ObjAst, OBJ_AST);
    TR_EXIT(1);
    return ast;
}

ObjStmt* pushNewStmt(ObjRoutine* routine, ObjType type, int line) {
    RS_ENTRY;
    TR_ENTRY;
    ObjStmt* stmt = NULL;
    switch (type) {
        case OBJ_STMT_EXPRESSION: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtExpression, OBJ_STMT_EXPRESSION); break;
        case OBJ_STMT_RETURN: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtExpression, OBJ_STMT_RETURN); break;
        case OBJ_STMT_YIELD: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtExpression, OBJ_STMT_YIELD); break;
        case OBJ_STMT_PRINT: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtExpression, OBJ_STMT_PRINT); break;
        case OBJ_STMT_ERROR: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtExpression, OBJ_STMT_ERROR); break;
        case OBJ_STMT_BLOCK: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtBlock, OBJ_STMT_BLOCK); break;
        case OBJ_STMT_IF: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtIf, OBJ_STMT_IF); break;
        case OBJ_STMT_WHILE: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtWhile, OBJ_STMT_WHILE); break;
        case OBJ_STMT_FOR: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtFor, OBJ_STMT_FOR); break;
        case OBJ_STMT_POKE: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtPoke, OBJ_STMT_POKE); break;
        case OBJ_STMT_PLACEDECLARATION: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtPlaceDeclaration, OBJ_STMT_PLACEDECLARATION); break;
        case OBJ_STMT_VARDECLARATION: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtVarDeclaration, OBJ_STMT_VARDECLARATION); break;
        case OBJ_STMT_FUNDECLARATION: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtFunDeclaration, OBJ_STMT_FUNDECLARATION); break;
        case OBJ_STMT_CLASSDECLARATION: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtClassDeclaration, OBJ_STMT_CLASSDECLARATION); break;
        case OBJ_STMT_FIELDDECLARATION: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtFieldDeclaration, OBJ_STMT_FIELDDECLARATION); break;
        default: assert(!"Unsupported statement type in pushNewStmt"); break;
    }
    push(routine, IMPL_OBJ_VAL(stmt));
    vm_object_owned(&stmt->obj);
    stmt->line = line;
    TR_EXIT(0);
    RS_EXIT(1);
    return stmt;
}

ObjStmt* pushNewStmtDeclaration(ObjRoutine* routine, ObjType type, const char* name, int nameLength, int line) {
    RS_ENTRY;
    TR_ENTRY;
    ObjStmt* stmt = pushNewStmt(routine, type, line);

    ObjString* objName = copyString(name, nameLength);
    switch (type) {
        case OBJ_STMT_VARDECLARATION: ((ObjStmtVarDeclaration*)stmt)->name = objName; break;
        case OBJ_STMT_FUNDECLARATION: ((ObjStmtFunDeclaration*)stmt)->name = objName; break;
        case OBJ_STMT_CLASSDECLARATION: ((ObjStmtClassDeclaration*)stmt)->name = objName; break;
        case OBJ_STMT_FIELDDECLARATION: ((ObjStmtFieldDeclaration*)stmt)->name = objName; break;
        default: assert(!"Unsupported statement type in pushNewStmtDeclaration"); break;
    }
    vm_object_owned(&objName->obj);
    TR_EXIT(0);
    RS_EXIT(1);
    return stmt;
}

void appendPlaceAlias(ObjRoutine* routine, ObjStmtPlaceDeclaration* place, ObjExpr* location, const char* name, int nameLength) {
    RS_ENTRY;
    TR_ENTRY;
    ObjPlaceAlias* alias = ALLOCATE_OBJ(ObjPlaceAlias, OBJ_PLACEALIAS);
    push(routine, IMPL_OBJ_VAL(alias));
    vm_object_owned(&alias->obj);
    alias->name = copyString(name, nameLength);
    vm_object_owned(&alias->name->obj);
    alias->location = location;
    appendToDynamicObjArray(&place->aliases, (Obj*)alias);
    pop1(routine);
    TR_EXIT(0);
    RS_EXIT(0);
}

bool isNilExpr(ObjExpr* expr) {
    if (expr->obj.type == OBJ_EXPR_VALUE_LITERAL) {
        ObjExprValueLiteral* lit = (ObjExprValueLiteral*)expr;
        return IS_NIL(lit->value);
    } else {
        return false;
    }
}

ObjExprOperation* newExprOperation(ObjExpr* rhs, ExprOp op) {
    TR_ENTRY;
    ObjExprOperation* operation = ALLOCATE_OBJ(ObjExprOperation, OBJ_EXPR_OPERATION);
    operation->rhs = rhs;
    operation->operation = op;

    TR_EXIT(1);
    return operation;
}

ObjExprGrouping* newExprGrouping(ObjExpr* expression) {
    TR_ENTRY;
    ObjExprGrouping* grp = ALLOCATE_OBJ(ObjExprGrouping, OBJ_EXPR_GROUPING);
    grp->expr.nextExpr = NULL;
    grp->expression = expression;
    TR_EXIT(0);
    return grp;
}

ObjExprNamedVariable* newExprNamedVariable(ObjRoutine* routine, const char* name, int nameLength) {
    RS_ENTRY;
    TR_ENTRY;
    ObjExprNamedVariable* var = ALLOCATE_OBJ(ObjExprNamedVariable, OBJ_EXPR_NAMEDVARIABLE);
    push(routine, IMPL_OBJ_VAL(var));
    vm_object_owned(&var->expr.obj);
    var->name = copyString(name, nameLength);
    vm_object_owned(&var->name->obj);
    TR_EXIT(0);
    RS_EXIT(1);
    return var;
}

ObjExprValueLiteral* newExprValueLiteral(ObjRoutine* routine, Value value) {
    RS_ENTRY;
    TR_ENTRY;
    ObjExprValueLiteral* lit = ALLOCATE_OBJ(ObjExprValueLiteral, OBJ_EXPR_VALUE_LITERAL);
    push(routine, IMPL_OBJ_VAL(lit));
    vm_value_owned(&lit->value);
    vm_object_owned(&lit->expr.obj);
    lit->value = value;
    TR_EXIT(0);
    RS_EXIT(1);
    return lit;
}

ObjExpr* newExprValueNil(ObjRoutine* routine) {
    RS_ENTRY;
    TR_ENTRY;
    ObjExpr* result = (ObjExpr*) newExprValueLiteral(routine, NIL_VAL);
    TR_EXIT(0);
    RS_EXIT(1);
    return result;
}

ObjExprValueLiteral* newExprStringLiteral(ObjRoutine* routine, const char* str, int strLength) {
    RS_ENTRY;
    TR_ENTRY;
    ObjExprValueLiteral* string = ALLOCATE_OBJ(ObjExprValueLiteral, OBJ_EXPR_VALUE_LITERAL);
    push(routine, IMPL_OBJ_VAL(string));
    string->value = STRING_VAL(copyStringWithEscapes(str, strLength));
    vm_value_owned(&string->value);
    vm_object_owned(&string->expr.obj);
    TR_EXIT(0);
    RS_EXIT(1);
    return string;
}

ObjExprValueLiteral* newExprNumberFromCint(ObjRoutine* routine, int constant) {
    RS_ENTRY;
    TR_ENTRY;
    ObjExprValueLiteral* lit = ALLOCATE_OBJ(ObjExprValueLiteral, OBJ_EXPR_VALUE_LITERAL);
    push(routine, IMPL_OBJ_VAL(lit));
    allocateIntValue(&lit->value, DECIMAL_DIGITS_BOUND(int));
    int_set_i(constant, AS_INT(lit->value));
    AS_BIG_SMALL_INT(lit->value).literal_ = true;
    AS_INT(lit->value)->literal_ = true;
    vm_value_owned(&lit->value);
    vm_object_owned(&lit->expr.obj);
    pop1(routine);
    TR_EXIT(0);
    RS_EXIT(0);
    return lit;
}

ObjExprValueLiteral* newExprNumberFromCstring(ObjRoutine* routine, const char* str, int strLength) {
    RS_ENTRY;
    TR_ENTRY;
    ObjExprValueLiteral* val = ALLOCATE_OBJ(ObjExprValueLiteral, OBJ_EXPR_VALUE_LITERAL);
    int il = INT_DIGITS_FOR_S(strLength);
    push(routine, IMPL_OBJ_VAL((Obj*)val));

    allocateIntValue(&val->value, il);
    int_set_s(str, AS_INT(val->value));
    AS_BIG_SMALL_INT(val->value).literal_ = true;
    AS_INT(val->value)->literal_ = true;

    vm_value_owned(&val->value);
    vm_object_owned(&val->expr.obj);
    pop1(routine);
    TR_EXIT(0);
    RS_EXIT(0);
    return val;
}

ObjExprValueLiteral* newExprNumberFromCuint64(ObjRoutine* routine, uint64_t number) {
    RS_ENTRY;
    TR_ENTRY;
    ObjExprValueLiteral* lit = ALLOCATE_OBJ(ObjExprValueLiteral, OBJ_EXPR_VALUE_LITERAL);
    push(routine, IMPL_OBJ_VAL(lit));
    allocateIntValueFromCuint64(&lit->value, number);
    AS_BIG_SMALL_INT(lit->value).literal_ = true;
    AS_INT(lit->value)->literal_ = true;
    vm_value_owned(&lit->value);
    vm_object_owned(&lit->expr.obj);
    pop1(routine);
    TR_EXIT(0);
    RS_EXIT(0);
    return lit;
}


ObjExprCall* newExprCall() {
    TR_ENTRY;
    ObjExprCall* call = ALLOCATE_OBJ(ObjExprCall, OBJ_EXPR_CALL);
    TR_EXIT(1);
    return call;
}

ObjExprCallBuiltin* newExprCallBuiltin(ObjExprBuiltin* callee) {
    TR_ENTRY;
    ObjExprCallBuiltin* call = ALLOCATE_OBJ(ObjExprCallBuiltin, OBJ_EXPR_CALL_BUILTIN);
    call->callee = callee;
    callee->calledImmediately = true;
    TR_EXIT(1);
    return call;
}

ObjExprCollectionInitializer* newExprCollectionInitializer() {
    TR_ENTRY;
    ObjExprCollectionInitializer* collection = ALLOCATE_OBJ(ObjExprCollectionInitializer, OBJ_EXPR_COLLECTION_INITIALIZER);
    TR_EXIT(1);
    return collection;
}

ObjExprCollectionElement* newExprCollectionElement() {
    TR_ENTRY;
    ObjExprCollectionElement* collection = ALLOCATE_OBJ(ObjExprCollectionElement, OBJ_EXPR_COLLECTION_ELEMENT);
    TR_EXIT(1);
    return collection;
}

ObjExprPair* newExprPair(ObjExpr* a, ObjExpr* b) {
    TR_ENTRY;
    ObjExprPair* pair = ALLOCATE_OBJ(ObjExprPair, OBJ_EXPR_PAIR);
    pair->a = a;
    pair->b = b;
    TR_EXIT(1);
    return pair;
}

ObjExprBuiltin* newExprBuiltin(ExprBuiltin fn, int arity) {
    TR_ENTRY;
    ObjExprBuiltin* builtin = ALLOCATE_OBJ(ObjExprBuiltin, OBJ_EXPR_BUILTIN);
    builtin->expr.nextExpr = NULL;
    builtin->builtin = fn;
    builtin->arity = arity;
    TR_EXIT(1);
    return builtin;
}

ObjExprDot* newExprDot(ObjRoutine* routine, const char* name, int nameLength) {
    RS_ENTRY;
    TR_ENTRY;
    ObjExprDot* expr = ALLOCATE_OBJ(ObjExprDot, OBJ_EXPR_DOT);
    push(routine, IMPL_OBJ_VAL(expr));
    vm_object_owned(&expr->expr.obj);
    expr->name = copyString(name, nameLength);
    vm_object_owned(&expr->name->obj);
    TR_EXIT(0);
    RS_EXIT(1);
    return expr;
}

ObjExprSuper* newExprSuper(ObjRoutine* routine, const char* name, int nameLength) {
    RS_ENTRY;
    TR_ENTRY;
    ObjExprSuper* expr = ALLOCATE_OBJ(ObjExprSuper, OBJ_EXPR_SUPER);
    push(routine, IMPL_OBJ_VAL(expr));
    vm_object_owned(&expr->expr.obj);
    expr->name = copyString(name, nameLength);
    vm_object_owned(&expr->name->obj);
    TR_EXIT(0);
    RS_EXIT(1);
    return expr;
}

ObjExprTypeLiteral* newExprType(ObjRoutine* routine, ExprTypeLiteral type) {
    RS_ENTRY;
    TR_ENTRY;
    ObjExprTypeLiteral* expr = ALLOCATE_OBJ(ObjExprTypeLiteral, OBJ_EXPR_TYPE);
    push(routine, IMPL_OBJ_VAL(expr));
    vm_object_owned(&expr->expr.obj);
    expr->type = type;
    TR_EXIT(1);
    RS_EXIT(1);
    return expr;
}

ObjExprTypeStruct* newExprTypeStruct(ObjRoutine* routine) {
    RS_ENTRY;
    TR_ENTRY;
    ObjExprTypeStruct* expr = ALLOCATE_OBJ(ObjExprTypeStruct, OBJ_EXPR_TYPE_STRUCT);
    push(routine, IMPL_OBJ_VAL(expr));
    vm_object_owned(&expr->expr.obj);
    TR_EXIT(1);
    RS_EXIT(1);
    return expr;
}

static int indendation = 0;

void printSourceValue(Value val) {
    fprintSourceValue(stdout, val);
}

void printIndentation() {
    for (int i = 0; i < indendation; i++) {
        printf("  ");
    }
}

static void printExprOperation(ObjExprOperation* opexpr) {
    switch (opexpr->operation) {
        case EXPR_OP_EQUAL: printf("=="); break;
        case EXPR_OP_GREATER: printf(">"); break;
        case EXPR_OP_RIGHT_SHIFT: printf(">>"); break;
        case EXPR_OP_LESS: printf("<"); break;
        case EXPR_OP_LEFT_SHIFT: printf("<<"); break;
        case EXPR_OP_ADD: printf("+"); break;
        case EXPR_OP_SUBTRACT: printf("-"); break;
        case EXPR_OP_MULTIPLY: printf("*"); break;
        case EXPR_OP_DIVIDE: printf("/"); break;
        case EXPR_OP_BIT_OR: printf("|"); break;
        case EXPR_OP_BIT_AND: printf("&"); break;
        case EXPR_OP_BIT_XOR: printf("^"); break;
        case EXPR_OP_MODULO: printf("%%"); break;
        case EXPR_OP_NOT_EQUAL: printf("!="); break;
        case EXPR_OP_GREATER_EQUAL: printf(">="); break;
        case EXPR_OP_LESS_EQUAL: printf("<="); break;
        case EXPR_OP_NOT: printf("!"); break;
        case EXPR_OP_NEGATE: printf("-"); break;
        case EXPR_OP_LOGICAL_AND: printf(" and "); break;
        case EXPR_OP_LOGICAL_OR: printf(" or "); break;
        case EXPR_OP_DEREF_PTR: printf("*"); break;
    }
    printf("(");
    printExpr(opexpr->rhs);
    printf(")");
    if (opexpr->assignment) {
        printf(" = ");
        printExpr(opexpr->assignment);
    }
}

void printCallArgs(DynamicObjArray* args) {
    printf("(");
    for (int i = 0; i < args->objectCount; i++) {
        printExpr((ObjExpr*)args->objects[i]);
        if (i < args->objectCount - 1) {
            printf(", ");
        }
    }
    printf(")");
}

void printExprDot(ObjExprDot* dot) {
    printf(".");
    printValue(STRING_VAL(dot->name));
    if (dot->assignment) {
        printf(" = ");
        printExpr(dot->assignment);
    } else if (dot->call) {
        printExpr((ObjExpr*)dot->call);
    }
}

void printExprSuper(ObjExprSuper* expr) {
    printf("super.");
    printValue(STRING_VAL(expr->name));
    if (expr->call) {
        printExpr((ObjExpr*)expr->call);
    }
}

void printExprBuiltin(ObjExprBuiltin* fn) {
    switch (fn->builtin) {
        case EXPR_BUILTIN_READ_YARG_SOURCE: printf("read_yarg_source"); break;
        case EXPR_BUILTIN_READ_XIP_FILE: printf("vm_read_xip_file"); break;
        case EXPR_BUILTIN_COMPILE: printf("compile"); break;
        case EXPR_BUILTIN_MAKE_ROUTINE: printf("make_routine"); break;
        case EXPR_BUILTIN_MAKE_CHANNEL: printf("make_channel"); break;
        case EXPR_BUILTIN_MAKE_SYNCGROUP: printf("make_sync_group"); break;
        case EXPR_BUILTIN_RESUME: printf("resume"); break;
        case EXPR_BUILTIN_START: printf("start"); break;
        case EXPR_BUILTIN_RECEIVE: printf("receive"); break;
        case EXPR_BUILTIN_SEND: printf("send"); break;
        case EXPR_BUILTIN_CPEEK: printf("cpeek"); break;
        case EXPR_BUILTIN_SHARE: printf("share"); break;
        case EXPR_BUILTIN_PEEK: printf("peek"); break;
        case EXPR_BUILTIN_LEN: printf("len"); break;
        case EXPR_BUILTIN_PIN: printf("pin"); break;
        case EXPR_BUILTIN_NEW: printf("new"); break;
        case EXPR_BUILTIN_INT8: printf("int8"); break;
        case EXPR_BUILTIN_UINT8: printf("uint8"); break;
        case EXPR_BUILTIN_INT16: printf("int16"); break;
        case EXPR_BUILTIN_UINT16: printf("uint16"); break;
        case EXPR_BUILTIN_INT32: printf("int32"); break;
        case EXPR_BUILTIN_UINT32: printf("uint32"); break;
        case EXPR_BUILTIN_INT64: printf("int64"); break;
        case EXPR_BUILTIN_UINT64: printf("uint64"); break;
        case EXPR_BUILTIN_TS_SET: printf("test_set"); break;
        case EXPR_BUILTIN_TS_READ: printf("test_read"); break;
        case EXPR_BUILTIN_TS_WRITE: printf("test_write"); break;
        case EXPR_BUILTIN_TS_INTERRUPT: printf("test_interrupt"); break;
        case EXPR_BUILTIN_TS_SYNC: printf("test_sync"); break;
        case EXPR_BUILTIN_INT: printf("int"); break;
        case EXPR_BUILTIN_MFLOAT64: printf("mfloat64"); break;
        case EXPR_BUILTIN_STRING: printf("string"); break;
        case EXPR_BUILTIN_LOAD: printf("load"); break;
    }
}

static void printExprType(ObjExpr* type) {
    if (isNilExpr(type)) {
        printf("any");
        return;
    } else if (type->obj.type == OBJ_EXPR_TYPE) {
        ObjExprTypeLiteral* typeObject = (ObjExprTypeLiteral*)type;

        switch (typeObject->type) {
            case EXPR_TYPE_LITERAL_MFLOAT64: printf("mfloat64"); break;
            case EXPR_TYPE_LITERAL_INT8: printf("int8"); break;
            case EXPR_TYPE_LITERAL_UINT8: printf("uint8"); break;
            case EXPR_TYPE_LITERAL_INT16: printf("int16"); break;
            case EXPR_TYPE_LITERAL_UINT16: printf("uint16"); break;
            case EXPR_TYPE_LITERAL_INT32: printf("int32"); break;
            case EXPR_TYPE_LITERAL_UINT32: printf("uint32"); break;
            case EXPR_TYPE_LITERAL_INT64: printf("int64"); break;
            case EXPR_TYPE_LITERAL_UINT64: printf("uint64"); break;
            case EXPR_TYPE_LITERAL_BOOL: printf("bool"); break;
            case EXPR_TYPE_LITERAL_STRING: printf("string"); break;
            case EXPR_TYPE_LITERAL_INT: printf("int"); break;
            default: printf("<unknown>"); break;
        }
    } else {
        printf("<unexpected type>");
    }
}

void printStructType(ObjExprTypeStruct* struct_) {
    printf("struct {\n");
    for (int i = 0; i < struct_->fieldsByIndex.count; i++) {
        Value x = struct_->fieldsByIndex.values[i];
        Obj* val = AS_OBJ(x);
        printStmts((ObjStmt*) val);
    }
    printf("}");
}

void printIndexedCollectionType(ObjExprTypeIndexedCollection* collection) {
    printf("[");
    if (collection->indexing) {
        printExpr(collection->indexing);
    }
    printf("]");
}

void printExpr(ObjExpr* expr) {
    ObjExpr* cursor = expr;
    while (cursor) {
        switch (cursor->obj.type) {
            case OBJ_EXPR_OPERATION: printExprOperation((ObjExprOperation*)cursor); break;
            case OBJ_EXPR_GROUPING: {
                ObjExprGrouping* expr = (ObjExprGrouping*)cursor;
                printf("(");
                printExpr(expr->expression);
                printf(")");
                break;
            }
            case OBJ_EXPR_NAMEDVARIABLE: {
                ObjExprNamedVariable* var = (ObjExprNamedVariable*)cursor;
                printValue(STRING_VAL(var->name));
                if (var->assignment) {
                    printf(" = ");
                    printExpr(var->assignment);
                }
                break;
            }
            case OBJ_EXPR_VALUE_LITERAL: {
                ObjExprValueLiteral* lit = (ObjExprValueLiteral*)cursor;
                printSourceValue(lit->value);
                break;
            }
            case OBJ_EXPR_CALL: {
                ObjExprCall* call = (ObjExprCall*)cursor;
                printCallArgs(&call->arguments);
                break;
            }
            case OBJ_EXPR_COLLECTION_INITIALIZER: {
                ObjExprCollectionInitializer* collection = (ObjExprCollectionInitializer*)cursor;
                printf("[");
                for (int i = 0; i < collection->initializers.objectCount; i++) {
                    printExpr((ObjExpr*)collection->initializers.objects[i]);
                    if (i < collection->initializers.objectCount - 1) {
                        printf(", ");
                    }
                }
                printf("]");
                break;
            }
            case OBJ_EXPR_COLLECTION_ELEMENT: {
                ObjExprCollectionElement* collection = (ObjExprCollectionElement*)cursor;
                printf("[");
                printExpr(collection->element);
                printf("]");
                if (collection->assignment) {
                    printf(" = ");
                    printExpr(collection->assignment);
                }
                break;
            }
            case OBJ_EXPR_PAIR: {
                ObjExprPair* pair = (ObjExprPair*)cursor;
                printExpr(pair->a);
                printf(":");
                printExpr(pair->b);
                break;
            }
            case OBJ_EXPR_BUILTIN: printExprBuiltin((ObjExprBuiltin*)cursor); break;
            case OBJ_EXPR_DOT: printExprDot((ObjExprDot*)cursor); break;
            case OBJ_EXPR_SUPER: printExprSuper((ObjExprSuper*)cursor); break;
            case OBJ_EXPR_TYPE: printExprType(cursor); break;
            case OBJ_EXPR_TYPE_STRUCT: printStructType((ObjExprTypeStruct*)cursor); break;
            case OBJ_EXPR_TYPE_INDEXED_COLLECTION: printIndexedCollectionType((ObjExprTypeIndexedCollection*)cursor); break;
            default: printf("<unknown>"); break;
        }
        cursor = cursor->nextExpr;
    }
}

void printStmtIf(ObjStmtIf* ctrl) {
    printf("if (");
    printExpr(ctrl->test);
    printf(")\n");
    printStmts(ctrl->ifStmt);
    if (ctrl->elseStmt) {
        printf("else\n");
        printStmts(ctrl->elseStmt);
    }
}

void printFunDeclaration(ObjStmtFunDeclaration* decl) {
    printf("fun ");
    printValue(STRING_VAL(decl->name));
    printCallArgs(&decl->parameters);
    printf("\n");
    printIndentation();
    printf("{\n");
    indendation++;
    printStmts(decl->body);
    indendation--;
    printIndentation();
    printf("}");
}

void printStmtWhile(ObjStmtWhile* loop) {
    printf("while (");
    printExpr(loop->test);
    printf(")\n");
    printStmts(loop->loop);
}

void printStmtFor(ObjStmtFor* loop) {
    printf("for (");
    printStmts(loop->initializer);
    printExpr(loop->condition);
    printf("; ");
    printExpr(loop->loopExpression);
    printf(")\n");
    printStmts(loop->body);
}

void printStmtClassDeclaration(ObjStmtClassDeclaration* class_) {
    printf("class ");
    printValue(STRING_VAL(class_->name));
    if (class_->superclass) {
        printf(" < ");
        printExpr(class_->superclass);
    }
    printf("\n{\n");
    indendation++;
    for (int i = 0; i < class_->methods.objectCount; i++) {
        printf("  ");
        printFunDeclaration((ObjStmtFunDeclaration*)class_->methods.objects[i]);
        printf("\n");
    }
    indendation--;
    printIndentation();
    printf("}");
}

void printStmtExpression(ObjStmtExpression* stmt) {
    switch (stmt->stmt.obj.type) {
        case OBJ_STMT_RETURN: printf("return "); break;
        case OBJ_STMT_YIELD: printf("yield "); break;
        case OBJ_STMT_PRINT: printf("print "); break;
        case OBJ_STMT_ERROR: printf("error "); break;
        case OBJ_STMT_EXPRESSION: break;
        default: break;
    }
    printExpr(stmt->expression);
    printf(";");
}

void printStmtPoke(ObjStmtPoke* stmt) {
    printf("poke ");
    printExpr(stmt->location);
    if (stmt->offset) {
        printf(", ");
        printExpr(stmt->offset);
    }
    printf(", ");
    printExpr(stmt->assignment);
    printf(";");
}

void printStmtVarDeclaration(ObjStmtVarDeclaration* decl) {
    printf("var ");
    if (decl->type) {
        printExpr(decl->type);
    }
    printf(" ");
    printValue(STRING_VAL(decl->name));
    if (decl->initialiser) {
        printf(" = ");
        printExpr(decl->initialiser);
    }
    printf(";");
}

static void printAliasDeclaration(ObjPlaceAlias* alias) {
    printExpr(alias->location);
    printf(" ");
    printValue(STRING_VAL(alias->name));
    printf(";");
}

static void printStmtPlaceDeclaration(ObjStmtPlaceDeclaration* decl) {
    printf("place ");
    printExpr(decl->type);
    printf(" ");
    if (decl->aliases.objectCount == 1) {
        ObjPlaceAlias* alias = (ObjPlaceAlias*) decl->aliases.objects[0];
        printAliasDeclaration(alias);
    } else if (decl->aliases.objectCount > 1) {
        printf(" {\n");
        for (int i = 0; i < decl->aliases.objectCount; i++ ) {
            ObjPlaceAlias* alias = (ObjPlaceAlias*) decl->aliases.objects[i];
            printAliasDeclaration(alias);
            printf("\n");
        }
        printf(" }");
    }
}

static void printStmtFieldDeclaration(ObjStmtFieldDeclaration* decl) {
    bool typeInfo = false;
    if (decl->type && !isNilExpr(decl->type)) {
        printExpr(decl->type);
        typeInfo = true;
    }

    if (decl->offset && !isNilExpr(decl->offset)) {
        printf("@");
        printExpr(decl->offset);
        typeInfo = true;
    }

    if (typeInfo) {
        printf(" ");
    }

    printValue(STRING_VAL(decl->name));
    printf(";");
}

void printStmtBlock(ObjStmtBlock* block) {
    printf("{\n");
    indendation++;
    printStmts(block->statements);
    indendation--;
    printf("}\n");
}

void printStmts(ObjStmt* stmts) {
    ObjStmt* cursor = stmts;
    while (cursor) {
        printIndentation();
        switch (cursor->obj.type) {
            case OBJ_STMT_RETURN: // fall through
            case OBJ_STMT_YIELD:
            case OBJ_STMT_PRINT:
            case OBJ_STMT_ERROR:
            case OBJ_STMT_EXPRESSION: printStmtExpression((ObjStmtExpression*)cursor); break;
            case OBJ_STMT_POKE: printStmtPoke((ObjStmtPoke*)cursor); break;
            case OBJ_STMT_VARDECLARATION: printStmtVarDeclaration((ObjStmtVarDeclaration*)cursor); break;
            case OBJ_STMT_PLACEDECLARATION: printStmtPlaceDeclaration((ObjStmtPlaceDeclaration*)cursor); break;
            case OBJ_STMT_BLOCK: printStmtBlock((ObjStmtBlock*)cursor); break;
            case OBJ_STMT_IF: printStmtIf((ObjStmtIf*)cursor); break;
            case OBJ_STMT_FUNDECLARATION: printFunDeclaration((ObjStmtFunDeclaration*)cursor); break;
            case OBJ_STMT_WHILE: printStmtWhile((ObjStmtWhile*)cursor); break;
            case OBJ_STMT_FOR: printStmtFor((ObjStmtFor*)cursor); break;
            case OBJ_STMT_CLASSDECLARATION: printStmtClassDeclaration((ObjStmtClassDeclaration*)cursor); break;
            case OBJ_STMT_FIELDDECLARATION: printStmtFieldDeclaration((ObjStmtFieldDeclaration*)cursor); break;
            default: printf("Unknown stmt;"); break;
        }
        printf("\n");
        cursor = cursor->nextStmt;
    }
}

ObjString* valueAsSourceString(Value value) {
    TR_ENTRY;
    if (IS_STRING(value)) {
        ObjString* str = AS_STRING(value);
        char* sourceStr = ALLOCATE(char, str->length + 3); // for quotes and null terminator
        snprintf(sourceStr, str->length + 3, "\"%s\"", str->chars);
        return takeString(sourceStr, str->length + 2);
    } else {
        ObjString* str = valueToString(value);
        return str;
    }
    TR_EXIT(1);
}


void fprintSourceValue(FILE* op, Value value) {
    TR_ENTRY;
    ObjString* str = valueAsSourceString(value);
    fprintf(op, "%s", str->chars);
    vm_object_owned(&str->obj);
    TR_EXIT(0);
}
