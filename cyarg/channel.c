#include "channel.h"

#include "common.h"
#include "object.h"
#include "object_gc_impl.h"
#include "vm.h"
#include "debug.h"
#include "yargtype.h"
#include "sync_group.h"
#include "vm_mutex.h"

#include <assert.h>
#include <stdio.h>
#ifdef CYARG_PTHREADS_SYNC
#include <semaphore.h>
#include <errno.h>
#include <fcntl.h>   // for O_CREAT
#include <sys/stat.h> // for S_IRUSR and S_IWUSR
#endif
#include <string.h>

typedef struct ObjChannelContainer {
    Obj obj;
    bool overflow;
    size_t writeCursor;
    vm_mutex lock;
    vm_mutex* lock_access;
#ifdef CYARG_PTHREADS_SYNC
    sem_t* access;
#endif

    Value* buffer;
    size_t bufferSize;
    volatile size_t occupied;
} ObjChannelContainer;

ObjChannelContainer* newChannel(ObjRoutine* routine, size_t capacity) {
    RS_ENTRY;
    TR_ENTRY;
    ObjChannelContainer* channel = ALLOCATE_OBJ(ObjChannelContainer, OBJ_CHANNELCONTAINER);
    push(routine, IMPL_OBJ_VAL(channel));
    vm_object_owned(&channel->obj);
    channel->overflow = false;

    channel->buffer = ALLOCATE(Value, capacity);
    channel->bufferSize = capacity;

    for (int i = 0; i < capacity; i++) {
        channel->buffer[i] = NIL_VAL;
    }
    vm_mutex_init(&channel->lock);
    channel->lock_access = &channel->lock;
#ifdef CYARG_PTHREADS_SYNC
    char name[24];
    snprintf(name, 24, "/yarg%p", channel);
    channel->access = sem_open(name, O_CREAT, S_IRUSR | S_IWUSR, 0);
    if (channel->access == SEM_FAILED) {
        runtimeError(routine, "Semaphore open failed.");
        TR_EXIT(0);
        RS_EXIT(0);
        return NULL;
    }
    EXIT_UNLESS(sem_trywait(channel->access) == -1 && errno == EAGAIN);
#endif
    TR_EXIT(0);
    RS_EXIT(1);
    return channel;
}

void gc_freeChannelObject(ObjChannelContainer* channel) {
    vm_mutex_deinit(&channel->lock);
#ifdef CYARG_PTHREADS_SYNC    
    EXIT_UNLESS(sem_close(channel->access) == 0);
#endif

    gc_free(channel->buffer);
}

static void channelMutexEnter(ObjChannelContainer* channel) {
    vm_mutex_enter_blocking(channel->lock_access);
}

static void channelMutexLeave(ObjChannelContainer* channel) {
    vm_mutex_exit(channel->lock_access);
}

size_t readCursor(const ObjChannelContainer* channel) {
    size_t count = channel->occupied;
    size_t size = channel->bufferSize;
    size_t cursor = (channel->writeCursor + size - count) % size;
    return cursor;
}

void markChannel(ObjChannelContainer* channel) {
    if (channel->buffer != 0) {
        channelMutexEnter((ObjChannelContainer*)channel);
        size_t cursor = readCursor(channel);
        for (int i = 0; i < channel->occupied; i++) {
            markValue(channel->buffer[cursor]);
            cursor = (cursor + 1) % channel->bufferSize;
        }
        channelMutexLeave((ObjChannelContainer*)channel);
    }
}

ObjString* channelToString(const ObjChannelContainer* channel) {
    char buffer[256];
    snprintf(buffer, sizeof(buffer), "channel{");
    size_t string_cursor = strlen(buffer);
    size_t cursor = readCursor(channel);
    for (int i = 0; i < channel->occupied; i++) {
        ObjString* valueStr = valueToString(channel->buffer[cursor]);
        snprintf(buffer + string_cursor, sizeof(buffer) - string_cursor, "%s", valueStr->chars);
        vm_object_owned(&valueStr->obj);
        string_cursor = strlen(buffer);
        if (i < channel->occupied - 1) {
            snprintf(buffer + string_cursor, sizeof(buffer) - string_cursor, ", ");
            string_cursor = strlen(buffer);
        }
        cursor = (cursor + 1) % channel->bufferSize;
    }
    snprintf(buffer + string_cursor, sizeof(buffer) - string_cursor, "}");
    return copyString(buffer, (int)strlen(buffer));
}

void sendChannel(ObjChannelContainer* channel, Value data) {
#ifdef CYARG_PICO_BUSY_SYNC
    while (channel->occupied == channel->bufferSize) {
        // stall/block until space
        tight_loop_contents();
    }
#endif

    channelMutexEnter(channel);
    channel->buffer[channel->writeCursor] = data;
    channel->occupied++;
    channel->writeCursor = (channel->writeCursor + 1) % channel->bufferSize;
    channel->overflow = false;
    channelMutexLeave(channel);

#ifdef CYARG_PTHREADS_SYNC
    EXIT_UNLESS(sem_post(channel->access) == 0);
#endif
}

Value collectFromChannel(ObjChannelContainer* channel) {
    Value result = NIL_VAL;

    channelMutexEnter(channel);
    size_t cursor = readCursor(channel);
    result = channel->buffer[cursor];
    assert(channel->occupied > 0);
    channel->occupied--;
    channel->overflow = false;
    channelMutexLeave(channel);

    return result;
}

Value receiveChannel(ObjChannelContainer* channel) {

#if defined (CYARG_PICO_BUSY_SYNC)
    while (channel->occupied == 0) {
        // stall/block until data
        tight_loop_contents();
    }
#elif defined(CYARG_PTHREADS_SYNC)
    int ret = sem_wait(channel->access);
    assert(ret != EAGAIN);
    assert(ret != EDEADLK);
    assert(ret != EINTR);
    assert(ret != EINVAL);
    EXIT_UNLESS(ret == 0);
#else
#error "No channel synchronization implementation for this build."
#endif
    return collectFromChannel(channel);
}

bool shareChannel(ObjChannelContainer* channel, Value data) {
    bool result = false;

    channelMutexEnter(channel);
    channel->buffer[channel->writeCursor] = data;
    channel->occupied++;
    channel->writeCursor = (channel->writeCursor + 1) % channel->bufferSize;
    if (channel->occupied > channel->bufferSize) {
        channel->overflow = true;
        channel->occupied = channel->bufferSize;
    }
    result = channel->overflow;
    channelMutexLeave(channel);

#ifdef CYARG_PTHREADS_SYNC
    if (!result) {
        EXIT_UNLESS(sem_post(channel->access) == 0);
    }
#endif

    return result;
}

Value peekChannel(ObjChannelContainer* channel) {
    Value result = NIL_VAL;

    if (channel->occupied > 0) {
        channelMutexEnter((ObjChannelContainer*)channel);
        result = channel->buffer[readCursor(channel)];
        channelMutexLeave((ObjChannelContainer*)channel);
    }

    return result;
}

void joinSyncGroup(ObjChannelContainer* channel, ObjSyncGroup* group) {
    vm_mutex_deinit(&channel->lock);
    channel->lock_access = getSyncGroupLock(group);
}

void leaveSyncGroup(ObjChannelContainer* channel, ObjSyncGroup* group) {
    vm_mutex_init(&channel->lock);
    channel->lock_access = &channel->lock;
}
