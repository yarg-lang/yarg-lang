#include "chunk.h"

#include <stdlib.h>
#include <assert.h>
#include <string.h>

#include "memory.h"
#include "object_gc.h"

void initChunk(Chunk* chunk) {
    chunk->count = 0;
    chunk->capacity = 0;
    chunk->code = NULL;
    chunk->numLines = 0;
    chunk->lineCapacity = 0;
    chunk->lines = 0;
    initDynamicValueArray(&chunk->constants);
}

void freeChunk(Chunk* chunk) {
    vm_free(chunk->code);
    vm_free(chunk->lines);
    freeDynamicValueArray(&chunk->constants);
}

void writeChunk(Chunk* chunk, uint8_t byte, int line) {
    TR_ENTRY;
    if (chunk->capacity < chunk->count + 1) {
        int oldCapacity = chunk->capacity;
        chunk->capacity = GROW_CAPACITY(oldCapacity);
        chunk->code = GROW_ARRAY(uint8_t, chunk->code, chunk->capacity);
    }

    chunk->code[chunk->count] = byte;
    chunk->count++;
    TR_EXIT(0);
}

int addConstant(Chunk* chunk, Value value) {

    for (int i = 0; i < chunk->constants.count; i++) {
        Value *is = &chunk->constants.values[i];

        if (valuesEqual(*is, value)) {
            return i;
        }
    }

    appendToDynamicValueArray(&chunk->constants, value);
    return chunk->constants.count - 1;
}
