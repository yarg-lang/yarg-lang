#include "vm_mutex.h"
#include "common.h"

#include <stdio.h>

#if defined(CYARG_PICO_SDK_SYNC)
#include <pico/sync.h>
#include <string.h>
#elif defined(CYARG_PTHREADS_SYNC)
#include <pthread.h>
#include <assert.h>
#include <errno.h>
#else
#error "No platform mutex implementation defined."
#endif

void vm_mutex_init_fixed(vm_mutex* cs, const char* name) {
#if defined(CYARG_PICO_SDK_SYNC)
    // TODO: replace with a more sophisticated
    // critical section initialization, likely based on
    // one spinlock?
    
    // we spin up some mutexes at startup, which are given
    // fixed assigments by name. The Pico SDK offers the OS1
    // & OS2 ids, plus the PICO_SPINLOCK_ID_CLAIM_FREE range
    // for this sort of stable assigment
    uint lock_num;
    if (name && strcmp(name, "vm.mem") == 0) {
        lock_num = PICO_SPINLOCK_ID_OS1;
        spin_lock_claim(lock_num);
    } else if (name && strcmp(name, "vm.env") == 0) {
        lock_num = PICO_SPINLOCK_ID_OS2;
        spin_lock_claim(lock_num);
    } else if (name && strcmp(name, "stringstore") == 0) {
        lock_num = spin_lock_claim_unused(true);
    } else if (name && strcmp(name, "vm.core0") == 0) {
        lock_num = spin_lock_claim_unused(true);
    } else if (name && strcmp(name, "vm.core1") == 0) {
        lock_num = spin_lock_claim_unused(true);
    } else {
        // dynamically created spinlocks (channels, routines after core0 & 1)
        // use the round-robin assigned 'striped' range, alongside
        // other SDK users. This will break with some lifetimes, so
        // will certainly need replacement.
        lock_num = next_striped_spin_lock_num();
        spin_lock_claim(lock_num);
    }
    critical_section_init_with_lock_num(cs, lock_num);
#elif defined(CYARG_PTHREADS_SYNC)
    pthread_mutexattr_t attr;
    EXIT_UNLESS(pthread_mutexattr_init(&attr) == 0);
    EXIT_UNLESS(pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_ERRORCHECK) == 0);
    EXIT_UNLESS(pthread_mutex_init(cs, &attr) == 0);
    EXIT_UNLESS(pthread_mutexattr_destroy(&attr) == 0);
#else
    #error "No platform critical section implementation defined."
#endif
}

void vm_mutex_init(vm_mutex* cs) {
    vm_mutex_init_fixed(cs, NULL);
}

void vm_mutex_deinit(vm_mutex* cs) {
#if defined(CYARG_PICO_SDK_SYNC)
    uint lock_num = spin_lock_get_num(cs->spin_lock);
    critical_section_deinit(cs);
    spin_lock_unclaim(lock_num);
#elif defined(CYARG_PTHREADS_SYNC)
    EXIT_UNLESS(pthread_mutex_destroy(cs) == 0);
#else
    #error "No platform critical section implementation defined."
#endif
}

void vm_mutex_enter_blocking(vm_mutex* cs) {
#if defined(CYARG_PICO_SDK_SYNC)
    critical_section_enter_blocking(cs);
#elif defined(CYARG_PTHREADS_SYNC)
    int result = pthread_mutex_lock(cs);
    assert(result != EINVAL);
    assert(result != EDEADLK);
    EXIT_UNLESS(result == 0);
#else
    #error "No platform critical section implementation defined."
#endif

}

void vm_mutex_exit(vm_mutex* cs) {
#if defined(CYARG_PICO_SDK_SYNC)
    critical_section_exit(cs);
#elif defined(CYARG_PTHREADS_SYNC)
    EXIT_UNLESS(pthread_mutex_unlock(cs) == 0);
#else
    #error "No platform critical section implementation defined."
#endif
}
