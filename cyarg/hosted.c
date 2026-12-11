#include "hosted.h"

#include "common.h"
#include "object_gc.h"
#include "object.h"
#include "debug.h"
#include "pack.h"
#include "vm.h"
#include "vmobject.h"
#include "packed_containers.h"
#include "fs/fs.h"
#include "memory.h"

#include <stdlib.h>
#include <sysexits.h>
#include <assert.h>
#include <string.h>

Host vmHost;

void reportErrors(Value errors) {
    assert(IS_UNIFORMARRAY(errors));

    size_t cardinality = arrayCardinality(errors);
    for (size_t i = 0; i < cardinality; i++) {
        Value error = arrayElement(errors, i);
        fprintf(stderr, "%s\n", AS_CSTRING(error));
        vm_value_owned(&error);
    }
}

int bootHosted() {
    vmHost.exitCode = EX_OK;

    InterpretResult result = bootXIP();

    if (result == INTERPRET_RUNTIME_ERROR) {
        reportErrors(vm.core0.error);
        return EX_SOFTWARE;
    } else {
        return vmHost.exitCode;
    }
}

int bootstrapHostedFile(const char* path) {
    TR_ENTRY;
    vmHost.exitCode = EX_OK;

    ObjString* pathString = copyString(path, (int) strlen(path));
    InterpretResult result = bootScript(pathString);
    vm_object_owned(&pathString->obj);

    TR_EXIT(0);
    if (result == INTERPRET_RUNTIME_ERROR) {
        reportErrors(vm.core0.error);
        TR_EXIT(0);
        return EX_SOFTWARE;
    } else {
        TR_EXIT(0);
        return vmHost.exitCode;
    }
}

int compileFile(const char* path, const char* outputPath) {

    ObjString* pathString = copyString(path, (int) strlen(path));

    Value compilerResult;
    InterpretResult result = compileScript(pathString, &compilerResult);

    Value compileErrors = structField(compilerResult, 0);
    Value compilerResultClosure = structField(compilerResult, 1);

    int exitCode = EX_OK;
    if (result == INTERPRET_RUNTIME_ERROR) {
        reportErrors(vm.core0.error);
        exitCode = EX_SOFTWARE;
    } else if (result == INTERPRET_OK && !IS_NIL(compileErrors)) {
        reportErrors(compileErrors);
        exitCode = EX_DATAERR;
    } else {
        if (outputPath && IS_CLOSURE(compilerResultClosure)) {
            exitCode = packScript(path, AS_CLOSURE(compilerResultClosure)->function, true, outputPath);
        }
    }

    vm_value_owned(&compilerResultClosure);
    vm_value_owned(&compileErrors);
    vm_value_owned(&compilerResult);
    vm_object_owned(&pathString->obj);

    return exitCode;
}

int disassembleFile(const char* path) {

    ObjString* pathString = copyString(path, (int)strlen(path));

    Value compilerResult;
    InterpretResult result = compileScript(pathString, &compilerResult);

    Value compileErrors = structField(compilerResult, 0);
    Value compilerResultClosure = structField(compilerResult, 1);

    char const *file = strrchr(path, '/');
    if (file == 0) {
        file = path;
    } else {
        file++;
    }

    int returnCode = EX_OK;

    if (result == INTERPRET_RUNTIME_ERROR) {
        reportErrors(vm.core0.error);
        returnCode = EX_SOFTWARE;
    } else if (result == INTERPRET_OK && !IS_NIL(compileErrors)) {
        reportErrors(compileErrors);
        returnCode = EX_DATAERR;
    } else {
        returnCode = EX_OK;
        ObjFunction* function = AS_CLOSURE(compilerResultClosure)->function;
        char* source = readFile(path);

        disassembleChunk(&function->chunk, file, source);
        vm_free(source);
    }

    vm_value_owned(&compilerResultClosure);
    vm_value_owned(&compileErrors);
    vm_value_owned(&compilerResult);
    vm_object_owned(&pathString->obj);

    return returnCode;
}
