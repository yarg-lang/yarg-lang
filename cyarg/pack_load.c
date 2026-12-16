#include "pack.h"

#include <stdlib.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>

#include "pack_format.h"
#include "object.h"
#include "object_gc.h"
#include "memory.h"
#include "object_gc.h"
#include "routine.h"
#include "yargobject.h"

enum { PACKAGE_OK = 0, PACKAGE_DATAERR = 65, PACKAGE_PROTOCOL = 71, PACKAGE_SOFTWARE = 70 };

int8_t const packageMagic[PACKAGE_MAGIC_LEN] = {0x79, 0x0a, 0x72, 0x67, 0xff, 0x42};
int16_t const packageVersion = 0x2608;

ObjFunction *loadPackageFromBuffer(ObjRoutine* routine, uint8_t* buffer, size_t bufferSize) {
    TR_ENTRY;
    RS_ENTRY;
    int r = PACKAGE_OK;

    ObjFunction **functions = 0; // todo - use a DynamicObjArray

    PackageFileHeader* h = (PackageFileHeader*)buffer;
    assert(sizeof *h == 24);

    if (memcmp(h->magic_, packageMagic, PACKAGE_MAGIC_LEN) != 0) {
        r = PACKAGE_PROTOCOL;
        goto exit;
    }
    if (h->version_ != packageVersion) {
        r = PACKAGE_DATAERR;
        goto exit;
    }

    assert(h->bodyLength_ == bufferSize - sizeof *h);

    uint8_t* const body = (uint8_t*)buffer + sizeof *h;
    assert((long)body % 8 == 0);

    double const *doubles = (double *)body;
    int64_t const *addresses = (int64_t *)(body + h->numDoubles_ * sizeof (double));
    uint8_t const *next =  (uint8_t *)addresses + h->numAddresses_ * sizeof (int64_t);

    typedef uint8_t Uint24[3];
    typedef struct {
        uint16_t numConsts_;
        uint16_t codeLength_;
        uint16_t arity_;
        uint16_t numUpvalues_;
        struct {
            uint8_t type_;
            Uint24 constOffset_;
        } typedIndexs[];
    } PackedChunk;
    PackedChunk const *chunks[256];

    DP(chunks__ = (uint32_t)(next - body));
    for (int i = 0; i < h->numChunks_; i++) {
        chunks[i] = (PackedChunk const *)next;
        next += 8 + 4 * chunks[i]->numConsts_;
    }
    uint8_t const *intFile = next;

    DP(ints__ = (uint32_t)(next - body));
    for (int i = 0; i < h->numInts_; i++) {
        Int const *thisInt = (Int const *)next;
        next += sizeof (Int) + sizeof (uint16_t) * thisInt->m_;
    }
    uint8_t const *stringFile = next;

    DP(strings__ = (uint32_t)(next - body));
    for (int i = 0; i < h->numStrings_; i++) {
        char const *thisString = (char const *)next;
        next += strlen(thisString) + 1;
        DP(printf("%s, %u, %u\n", thisString, (uint32_t)((next - body) - strings__), (uint32_t)(next - body)));
    }

    ObjFunction *currentFunction;
    functions = vm_allocate(h->numChunks_ * sizeof (ObjFunction *));

    for (int i = 0; i < h->numChunks_; i++) {
        functions[i] = newFunction();
        push(routine, FUNCTION_VAL(functions[i]));
        vm_object_owned(&functions[i]->obj);
    }

    uint8_t const *startOfCode = next;
    DP(code__ = (uint32_t)(next - body));
    for (int i = 0; i < h->numChunks_; i++) {
        currentFunction = functions[i];
        initDynamicValueArray(&currentFunction->chunk.constants);
        currentFunction->chunk.xip = true;
        currentFunction->chunk.code = (uint8_t *)next; // discard the const and hope the vm does the right thing
        currentFunction->chunk.count = chunks[i]->codeLength_;
        currentFunction->arity = chunks[i]->arity_;
        currentFunction->upvalueCount = chunks[i]->numUpvalues_;
        next += chunks[i]->codeLength_;
    }

    DP(lines__ = (uint32_t)(next - body));
    DP(printf("line, offset\n"));
    for (int i = 0; i < h->numLines_; i++) {
        int offset = 0;
        memcpy(&offset, next, 3);
        if (offset != 0xffffff) {
            for (int c = 0; c < h->numChunks_; c++) {
                ObjFunction *cf = functions[c];
                size_t start = cf->chunk.code - startOfCode;
                size_t end = start + cf->chunk.count;
                if (offset >= start && offset < end) {
                    DP(printf("%d, %d, %d\n", i + 1, offset, offset - (int)start));
                    if (cf->chunk.numLines == cf->chunk.lineCapacity) {
                        int capacity = cf->chunk.lineCapacity;
                        int newCapacity = capacity + 16;
                        cf->chunk.lineCapacity = newCapacity;
                        cf->chunk.lines = vm_reallocate(cf->chunk.lines, sizeof (ChunkSource) * newCapacity);
                    }
                    cf->chunk.lines[cf->chunk.numLines++] = (ChunkSource){ .address = offset - start, .line = i + 1};
                    break;
                }
            }
        }
        next += 3;
    }

    DP(names__ = (uint32_t)(next - body));
    if (h->numLines_ > 0) {
        for (int i = 0; i < h->numChunks_; i++) {
            functions[i]->fName = copyString((char *)next, (int)strlen((char *)next)); // todo - mark as xip
            vm_object_owned(&functions[i]->fName->obj);
            next += 16;
        }
    }

    DP(end__ = (uint32_t)(next - body));
    assert(h->numChunks_ >= 1);
    for (int i = 0; i < h->numChunks_; i++) {
        currentFunction = functions[i];
        DP(printf("Chunk:%d code@%p numConsts:%d\n", i, currentFunction->chunk.code, (int)chunks[i]->numConsts_));
        for (int c = 0; c < chunks[i]->numConsts_; c++) {
            uint32_t index = 0;
            memcpy(&index, chunks[i]->typedIndexs[c].constOffset_, 3);
            uint8_t type = chunks[i]->typedIndexs[c].type_;
#if defined (DEBUG_PACK)
            static const char *typesName[] = {"string", "int", "float", "fun", "addr"};
            printf("%d %s@%u", (int)c, typesName[type], index);
#endif
            switch (type) {
            case PACK_CONST_TYPE_S: {
                char *thisString = (char *)&stringFile[index];
                ObjString *obj = copyString(thisString, (int)strlen(thisString)); // mark as xip
                appendToDynamicValueArray(&currentFunction->chunk.constants, STRING_VAL(obj));
                vm_object_owned(&obj->obj);
                DP(printf(":\"%s\"", thisString));
                break;
            }
            case PACK_CONST_TYPE_I: {
                Int const *thisInt = (Int const *)&intFile[index];
                Value value;
                allocateIntValue(&value, thisInt->d_);
                Int *loadedInt = AS_INT(value);
                memcpy(loadedInt, thisInt, sizeof (Int) + loadedInt->m_ * sizeof (uint16_t)); // should be able to shallow copy
                appendToDynamicValueArray(&currentFunction->chunk.constants, value);
                vm_value_owned(&value);
                DP(printf(":"); int_print(thisInt));
                break;
            }
            case PACK_CONST_TYPE_D: {
                double thisFloat = doubles[index];
                appendToDynamicValueArray(&currentFunction->chunk.constants, DOUBLE_VAL(thisFloat)); // should be able to shallow copy
                DP(printf(":%f", thisFloat));
                break;
            }
            case PACK_CONST_TYPE_F: {
                ObjFunction *thisFun = functions[index];
                appendToDynamicValueArray(&currentFunction->chunk.constants, FUNCTION_VAL(thisFun));
#if defined DEBUG_PACK
                if (thisFun->fName != 0) {
                    char name[21];
                    int len = thisFun->fName->length;
                    len = len > 20 ? 20 : len;
                    memcpy(name, thisFun->fName->chars, len);
                    name[len] = '\0';
                    printf(":%s", name);
                } else {
                    printf(":<no name>");
                }
#endif // defined DEBUG_PACK
                break;
            }
            case PACK_CONST_TYPE_A: {
                int64_t thisAddress = addresses[index];
                appendToDynamicValueArray(&currentFunction->chunk.constants, ADDRESS_VAL((uintptr_t)thisAddress)); // should be able to shallow copy
                DP(printf(":%llx", thisAddress));
                break;
            }
            }
            DP(printf("\n"));
        }
        RS_EXIT(h->numChunks_);
    }

exit:
    if (functions != 0) {
        currentFunction = functions[0];
        for (int i = 1; i < h->numChunks_; i++) {
            pop1(routine); // all functions except currentFunction
        }
        vm_free(functions);
    } else {
        currentFunction = 0;
    }

    DP(printf("chunks__:%u\nints__:%u\nstrings__:%u\ncode__:%u\nlines__:%u\nnames__:%u\nend__:%u\n", chunks__, ints__, strings__, code__, lines__, names__, end__));

    if (r == PACKAGE_OK) {
        TR_EXIT(0);
        RS_EXIT(1);
        return currentFunction;
    } else {
        TR_EXIT(0);
        RS_EXIT(0);
        return 0;
    }
}
