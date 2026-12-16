#include "vm_mutex.h"
#include "common.h"

#include <stdio.h>

#if defined(CYARG_PICO_SDK_SYNC)
#include <pico/sync.h>
#elif defined(CYARG_PTHREADS_SYNC)
#include <pthread.h>
#include <assert.h>
#include <errno.h>
#else
#error "No platform mutex implementation defined."
#endif

void vm_mutex_init(vm_mutex* cs) {
#if defined(CYARG_PICO_SDK_SYNC)
    // use the 'striped' spin lock mechanism provided by the Pico SDK
    // this gives us 8 spinlocks to consume by default. 
    // TODO: handle exhaustion of spinlocks.
    uint lock_num = next_striped_spin_lock_num();
    spin_lock_claim(lock_num);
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
