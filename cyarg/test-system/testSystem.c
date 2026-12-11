//
//  testSystem.c
//  yarg
//
//  Created by dlm on 31/10/2025.
//

#include "testSystem.h"

#include "../common.h"
#include "testIntrinsics.h"
#include "../object.h"
#include "../memory.h"
#include "../object_gc.h"

#include <pthread.h>
#include <stdbool.h>
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>

enum TsExpectedType
{
    TsExpectedRead,
    TsExpectedReadAny,
    TsExpectedWrite,
    TsExpectedWriteAny
};

typedef struct TsExpected {
    int n_;
    int e_;
    struct TsExpectedItem {
        enum TsExpectedType operation_;
        size_t address_;
        size_t value_;
    } *i_;
    pthread_mutex_t mutex_;
} TsExpected;

typedef struct TsMemory {
    int n_;
    int e_;
    struct TsMemoryItem {
        size_t address_;
        size_t value_;
    } *i_;
    pthread_mutex_t mutex_;
} TsMemory;

typedef struct TsScheduledInterrupts {
    int n_;
    int e_;
    uint32_t *i_;
    pthread_mutex_t mutex_;
} TsScheduledInterrupts;

typedef struct TsInterruptHandlers {
    int n_;
    int e_;
    struct TsInterruptHandler {
        pthread_t t_;
        uint32_t id_;
        void (*isr_)(void);
        enum State {
            Installing,
            Waiting,
            Go,
            Running,
            Die,
            Dead
        } state_;
    } *i_;
    pthread_mutex_t itemsMutex_;

    pthread_mutex_t *triggerOrDoneMutex_;
    pthread_cond_t triggerInterrupts_; // test-system sets handlers running
    pthread_cond_t doneInterrupts_; // last running handler completes, handler is created or handler is killed
    int numWaiting_; // protected by triggerOrDoneMutex_
} TsInterruptHandlers;

typedef struct TestSystem
{
    TsExpected expected_;
    TsMemory memory_;
    TsInterruptHandlers handlers_;
    TsScheduledInterrupts scheduled_;

    pthread_mutex_t logMutex_;
    TsLog log_;
} TestSystem;

static void *simulateInterrupt(void *); // thread entry

static TestSystem *self(void);
static void extend(void *, size_t); // ensure appropriate mutex is held

static size_t sRead(size_t address);
static void sWrite(size_t address, size_t value);
static void addInterruptHandler(uint32_t intId, void (*address)(void));
static void removeInterruptHandler(uint32_t intId, void (*address)(void));
static void tslog(char const *, ...);
static int triggerPendingInterrupts(void);

struct { char *name; int number_; } lut[] =
{
    {"TIMER_IRQ_0", 0},
    {"TIMER_IRQ_1", 1},
    {"TIMER_IRQ_2", 2},
    {"TIMER_IRQ_3", 3},
    {"PWM_IRQ_WRAP", 4},
    {"USBCTRL_IRQ", 5},
    {"XIP_IRQ", 6},
    {"PIO0_IRQ_0", 7},
    {"PIO0_IRQ_1", 8},
    {"PIO1_IRQ_0", 9},
    {"PIO1_IRQ_1", 10},
    {"DMA_IRQ_0", 11},
    {"DMA_IRQ_1", 12},
    {"IO_IRQ_BANK0", 13},
    {"IO_IRQ_QSPI", 14},
    {"SIO_IRQ_PROC0", 15},
    {"SIO_IRQ_PROC1", 16},
    {"CLOCKS_IRQ", 17},
    {"SPI0_IRQ", 18},
    {"SPI1_IRQ", 19},
    {"UART0_IRQ", 20},
    {"UART1_IRQ", 21},
    {"ADC0_IRQ_FIFO", 22},
    {"I2C0_IRQ", 23},
    {"I2C1_IRQ", 24},
    {"RTC_IRQ", 24},
    {"TIMER0_IRQ_0", 0},
    {"TIMER0_IRQ_1", 1},
    {"TIMER0_IRQ_2", 2},
    {"TIMER0_IRQ_3", 3},
    {"TIMER1_IRQ_0", 4},
    {"TIMER1_IRQ_1", 5},
    {"TIMER1_IRQ_2", 6},
    {"TIMER1_IRQ_3", 7},
    {"PWM_IRQ_WRAP_0", 8},
    {"PWM_IRQ_WRAP_1", 9},
    {"2350_DMA_IRQ_0", 10},
    {"2350_DMA_IRQ_1", 11},
    {"DMA_IRQ_2", 12},
    {"DMA_IRQ_3", 13},
    {"2350_USBCTRL_IRQ", 14},
    {"2350_PIO0_IRQ_0", 15},
    {"2350_PIO0_IRQ_1", 16},
    {"2350_PIO1_IRQ_0", 17},
    {"2350_PIO1_IRQ_1", 18},
    {"PIO2_IRQ_0", 19},
    {"PIO2_IRQ_1", 20},
    {"2350_IO_IRQ_BANK0", 21},
    {"IO_IRQ_BANK0_NS", 22},
    {"2350_IO_IRQ_QSPI", 23},
    {"IO_IRQ_QSPI_NS", 24},
    {"SIO_IRQ_FIFO", 25},
    {"SIO_IRQ_BELL", 26},
    {"SIO_IRQ_FIFO_NS", 27},
    {"SIO_IRQ_BELL_NS", 28},
    {"SIO_IRQ_MTIMECMP", 29},
    {"2350_CLOCKS_IRQ", 30},
    {"2350_SPI0_IRQ", 31},
    {"2350_SPI1_IRQ", 32},
    {"2350_UART0_IRQ", 33},
    {"2350_UART1_IRQ", 34},
    {"ADC_IRQ_FIFO", 35},
    {"2350_I2C0_IRQ", 36},
    {"2350_I2C1_IRQ", 37},
    {"OTP_IRQ", 38},
    {"TRNG_IRQ", 39},
    {"PROC0_IRQ_CTI", 40},
    {"PROC1_IRQ_CTI", 41},
    {"PLL_SYS_IRQ", 42},
    {"PLL_USB_IRQ", 43},
    {"POWMAN_IRQ_POW", 44},
    {"POWMAN_IRQ_TIMER", 45},
    {"SPAREIRQ_IRQ_0", 46},
    {"SPAREIRQ_IRQ_1", 47},
    {"SPAREIRQ_IRQ_2", 48},
    {"SPAREIRQ_IRQ_3", 49},
    {"SPAREIRQ_IRQ_4", 50},
    {"SPAREIRQ_IRQ_5", 51}
};

TestSystem *self(void)
{
    static TestSystem ts;
    static bool firstTime = true; // the first time self() is called there are no threads so this is safe
    if (firstTime)
    {
        firstTime = false;
        EXIT_UNLESS(pthread_cond_init(&ts.handlers_.triggerInterrupts_, 0) == 0);
        EXIT_UNLESS(pthread_cond_init(&ts.handlers_.doneInterrupts_, 0) == 0);
        EXIT_UNLESS(pthread_mutex_init(&ts.expected_.mutex_, 0) == 0);
        EXIT_UNLESS(pthread_mutex_init(&ts.memory_.mutex_, 0) == 0);
        EXIT_UNLESS(pthread_mutex_init(&ts.scheduled_.mutex_, 0) == 0);
        EXIT_UNLESS(pthread_mutex_init(&ts.handlers_.itemsMutex_, 0) == 0);
//        pthread_mutex_init(&ts.handlers_.triggerOrDoneMutex_, 0);

        ts.handlers_.triggerOrDoneMutex_ = &ts.handlers_.itemsMutex_;
        EXIT_UNLESS(pthread_mutex_init(&ts.logMutex_, 0) == 0);
    }
    return (TestSystem *)&ts;
}

// use on VM shutdown, to account for all memory allocated in the VM.
void ts_end_session(void) {
    TestSystem *ts = self();

    for (size_t i = 0; i < ts->log_.n_; i++)
    {
        vm_free(ts->log_.i_[i]);
    }
    vm_free(ts->log_.i_);

    vm_free(ts->expected_.i_);
    vm_free(ts->memory_.i_);
    vm_free(ts->handlers_.i_);
    vm_free(ts->scheduled_.i_);
}

size_t tsRead(size_t address)
{
    return sRead(address);
}

void tsWrite(size_t address, size_t value)
{
    sWrite(address, value);
}

void tsAddInterruptHandler(uint32_t intId, void (*address)(void))
{
    addInterruptHandler(intId, address);
}

void tsRemoveInterruptHandler(uint32_t intId, void (*address)(void))
{
    removeInterruptHandler(intId, address);
}

void *simulateInterrupt(void *indexAsP) // thread entry
{
    uint32_t index = (uint32_t)(uintptr_t)indexAsP;
    TestSystem *ts = self();

    uint32_t id = UINT32_MAX;
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->handlers_.itemsMutex_) == 0);
        id = ts->handlers_.i_[index].id_;

        assert(ts->handlers_.i_[index].state_ == Installing);

        ts->handlers_.i_[index].state_ = Waiting;
        EXIT_UNLESS(pthread_mutex_unlock(&ts->handlers_.itemsMutex_) == 0);
    }

    while (1)
    {
        enum State s;
        {
            EXIT_UNLESS(pthread_mutex_lock(&ts->handlers_.itemsMutex_) == 0);
            s = ts->handlers_.i_[index].state_;
            EXIT_UNLESS(pthread_mutex_unlock(&ts->handlers_.itemsMutex_) == 0);
        }
        {
            EXIT_UNLESS(pthread_mutex_lock(ts->handlers_.triggerOrDoneMutex_) == 0);
            ts->handlers_.numWaiting_++;
            EXIT_UNLESS(pthread_cond_signal(&ts->handlers_.doneInterrupts_) == 0);
            EXIT_UNLESS(pthread_mutex_unlock(ts->handlers_.triggerOrDoneMutex_) == 0);
        }
        if (s == Dead)
        {
            return 0;
        }

        {
            EXIT_UNLESS(pthread_mutex_lock(ts->handlers_.triggerOrDoneMutex_) == 0);
            int e = 0;
            while (ts->handlers_.i_[index].state_ == Waiting)
            {
                e = pthread_cond_wait(&ts->handlers_.triggerInterrupts_, ts->handlers_.triggerOrDoneMutex_); // unlocks then locks triggerOrDoneMutex_
            }
            assert(e == 0);
            EXIT_UNLESS(pthread_mutex_unlock(ts->handlers_.triggerOrDoneMutex_) == 0);
        }
        void (*theIsr)() = 0;
        {
            EXIT_UNLESS(pthread_mutex_lock(&ts->handlers_.itemsMutex_) == 0);
            s = ts->handlers_.i_[index].state_;
            if (s == Die)
            {
                s = ts->handlers_.i_[index].state_ = Dead;
            }
            else if (s == Go)
            {
                s = ts->handlers_.i_[index].state_ = Running;
                theIsr = ts->handlers_.i_[index].isr_;
            }
            else
            {
                assert(s == Waiting);
            }
            EXIT_UNLESS(pthread_mutex_unlock(&ts->handlers_.itemsMutex_) == 0);
        }
        if (s != Running) continue;

        if (theIsr != 0)
        {
            usleep(10000l * (rand() % 11));
            TR_ENTRY;
            (*theIsr)();
            TR_EXIT(0);
        }
        else
        {
            tslog("missing irq_add_shared_handler(%u, , );", id);
        }
        {
            EXIT_UNLESS(pthread_mutex_lock(&ts->handlers_.itemsMutex_) == 0);
            ts->handlers_.i_[index].state_ = Waiting;
            EXIT_UNLESS(pthread_mutex_unlock(&ts->handlers_.itemsMutex_) == 0);
        }
    }
}

// system under test interface
size_t sRead(size_t address)
{
    TestSystem *ts = self();

    bool writtenOrSet = false;
    size_t valueWrittenOrSet;
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->memory_.mutex_) == 0);
        for (int i = 0; i < ts->memory_.n_; i++)
        {
            if (ts->memory_.i_[i].address_ == address)
            {
                writtenOrSet = true;
                valueWrittenOrSet = ts->memory_.i_[i].value_;
                break;
            }
        }
        EXIT_UNLESS(pthread_mutex_unlock(&ts->memory_.mutex_) == 0);
    }
    if (writtenOrSet)
    {
        bool read = false;
        int i = 0;
        {
            EXIT_UNLESS(pthread_mutex_lock(&ts->expected_.mutex_) == 0);
            for (; i < ts->expected_.n_; i++)
            {
                if (ts->expected_.i_[i].operation_ == TsExpectedRead &&
                    ts->expected_.i_[i].address_ == address &&
                    ts->expected_.i_[i].value_ == valueWrittenOrSet)
                {
                    read = true;
                    break;
                }
            }
            if (read)
            {
                for (i++; i < ts->expected_.n_; i++)
                {
                    ts->expected_.i_[i - 1] = ts->expected_.i_[i];
                }
                ts->expected_.n_--;
            }
            EXIT_UNLESS(pthread_mutex_unlock(&ts->expected_.mutex_) == 0);
        }
        if (!read)
        {
            i = 0;
            {
                EXIT_UNLESS(pthread_mutex_lock(&ts->expected_.mutex_) == 0);
                for (; i < ts->expected_.n_; i++)
                {
                    if (ts->expected_.i_[i].operation_ == TsExpectedReadAny && ts->expected_.i_[i].address_ == address)
                    {
                        read = true;
                        break;
                    }
                }
                if (read)
                {
                    for (i++; i < ts->expected_.n_; i++)
                    {
                        ts->expected_.i_[i - 1] = ts->expected_.i_[i];
                    }
                    ts->expected_.n_--;
                }
                EXIT_UNLESS(pthread_mutex_unlock(&ts->expected_.mutex_) == 0);
            }
        }
        if (!read)
        {
            tslog("missing test_read(0x%06x);", address);
        }
    }
    else
    {
        tslog("missing poke/test_set 0x%06x", address);
        valueWrittenOrSet = 0xa5a5a5u;
    }
    return valueWrittenOrSet;
}
    
void sWrite(size_t address, size_t value)
{
    TestSystem *ts = self();
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->memory_.mutex_) == 0);
        int i = 0;
        for (; i < ts->memory_.n_; i++)
        {
            if (ts->memory_.i_[i].address_ == address)
            {
                ts->memory_.i_[i].value_ = value;
                break;
            }
        }
        extend(&ts->memory_, sizeof ts->memory_.i_[0]);
        ts->memory_.i_[ts->memory_.n_++] = (struct TsMemoryItem){address, value};
        EXIT_UNLESS(pthread_mutex_unlock(&ts->memory_.mutex_) == 0);
    }

    bool written = false;
    int i = 0;
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->expected_.mutex_) == 0);
        for (; i < ts->expected_.n_; i++)
        {
            if (ts->expected_.i_[i].operation_ == TsExpectedWrite &&
                ts->expected_.i_[i].address_ == address &&
                ts->expected_.i_[i].value_ == value)
            {
                written = true;
                break;
            }
        }
        if (written)
        {
            for (i++; i < ts->expected_.n_; i++)
            {
                ts->expected_.i_[i - 1] = ts->expected_.i_[i];
            }
            ts->expected_.n_--;
        }
        EXIT_UNLESS(pthread_mutex_unlock(&ts->expected_.mutex_) == 0);
    }
    if (!written)
    {
        i = 0;
        {
            EXIT_UNLESS(pthread_mutex_lock(&ts->expected_.mutex_) == 0);
            for (; i < ts->expected_.n_; i++)
            {
                if (ts->expected_.i_[i].operation_ == TsExpectedWriteAny && ts->expected_.i_[i].address_ == address)
                {
                    written = true;
                    break;
                }
            }
            if (written)
            {
                for (i++; i < ts->expected_.n_; i++)
                {
                    ts->expected_.i_[i - 1] = ts->expected_.i_[i];
                }
                ts->expected_.n_--;
            }
            EXIT_UNLESS(pthread_mutex_unlock(&ts->expected_.mutex_) == 0);
        }
    }
    if (!written)
    {
        tslog("missing test_write(0x%06x, %u);", address, value);
    }
}

void addInterruptHandler(uint32_t intId, void (*address)(void))
{
    TestSystem *ts = self();

    struct TsInterruptHandler *newHandler = 0;
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->handlers_.itemsMutex_) == 0);
        for (int i = 0; i < ts->handlers_.n_; i++)
        {
            if (ts->handlers_.i_[i].id_ == intId && ts->handlers_.i_[i].isr_ == address)
            {
                newHandler = &ts->handlers_.i_[i];
                break;
            }
        }
        if (newHandler == 0)
        {
            extend(&ts->handlers_, sizeof ts->handlers_.i_[0]);
            newHandler = &ts->handlers_.i_[ts->handlers_.n_++];
            newHandler->id_ = intId;
            newHandler->isr_ = address;
            newHandler->state_ = Installing;
            EXIT_UNLESS(pthread_create(&newHandler->t_, 0, simulateInterrupt, (void *)(uintptr_t)(ts->handlers_.n_ - 1)) == 0);
        }
        EXIT_UNLESS(pthread_mutex_unlock(&ts->handlers_.itemsMutex_) == 0);
    }
    if (newHandler != 0)
    {
        EXIT_UNLESS(pthread_mutex_lock(ts->handlers_.triggerOrDoneMutex_) == 0);
        int e = 0;
        while (newHandler->state_ == Installing)
        {
            e = pthread_cond_wait(&ts->handlers_.doneInterrupts_, ts->handlers_.triggerOrDoneMutex_); // unlocks (allows all triggered handlers to run) then locks triggerOrDoneMutex_
        }
        assert(e == 0);
        EXIT_UNLESS(pthread_mutex_unlock(ts->handlers_.triggerOrDoneMutex_) == 0);
    }
    else
    {
        tslog("missing irq_remove_handler(%u, );", intId);
    }
}

void removeInterruptHandler(uint32_t intId, void (*address)(void))
{
    TestSystem *ts = self();

    bool added = false;
    {
        EXIT_UNLESS(pthread_mutex_unlock(&ts->handlers_.itemsMutex_) == 0);
        int i = 0;
        for (; i < ts->handlers_.n_; i++)
        {
            if (ts->handlers_.i_[i].id_ == intId && ts->handlers_.i_[i].isr_ == address)
            {
                added = true;
                break;
            }
        }
        if (added)
        {
            for (i++; i < ts->expected_.n_; i++)
            {
                ts->handlers_.i_[i - 1] = ts->handlers_.i_[i];
            }
            ts->handlers_.n_--;
        }
        EXIT_UNLESS(pthread_mutex_unlock(&ts->handlers_.itemsMutex_) == 0);
    }
    if (!added)
    {
        tslog("missing irq_add_shared_handler(%u, , );", intId);
    }
}

void tslog(char const *s, ...)
{
    va_list args;
    va_start(args, s);
    int len = vsnprintf((char *)0, 0, s, args);
    va_end(args);

    len++;

    char *newString = vm_allocate(len);
    va_start(args, s);
    (void)vsnprintf(newString, len, s, args);
    va_end(args);

    TestSystem *ts = self();
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->logMutex_) == 0);
        extend(&ts->log_, sizeof ts->log_.i_[0]);
        ts->log_.i_[ts->log_.n_++] = newString;
        EXIT_UNLESS(pthread_mutex_unlock(&ts->logMutex_) == 0);
    }
}

// test code interface
int triggerPendingInterrupts()
{
    TestSystem *ts = self();

    int numberHandlersReadyToGo = 0;
    bool done = false;
    while (1)
    {
        uint32_t id;
        {
            EXIT_UNLESS(pthread_mutex_lock(&ts->scheduled_.mutex_) == 0);
            done = ts->scheduled_.n_ == 0;
            if (done)
            {
                EXIT_UNLESS(pthread_mutex_unlock(&ts->scheduled_.mutex_) == 0);
                break;
            }
            id = ts->scheduled_.i_[0];
            for (int i = 1; i < ts->scheduled_.n_; i++)
            {
                ts->scheduled_.i_[i - 1] = ts->scheduled_.i_[i];
            }
            ts->scheduled_.n_--;
            EXIT_UNLESS(pthread_mutex_unlock(&ts->scheduled_.mutex_) == 0);
        }
        {
            EXIT_UNLESS(pthread_mutex_lock(&ts->handlers_.itemsMutex_) == 0);
            for (int i = 0; i < ts->handlers_.n_; i++)
            {
                if (ts->handlers_.i_[i].id_ == id)
                {
                    if (ts->handlers_.i_[i].state_ == Waiting)
                    {
                        ts->handlers_.i_[i].state_ = Go;
                        numberHandlersReadyToGo++;
                    }
                }
            }
            EXIT_UNLESS(pthread_mutex_unlock(&ts->handlers_.itemsMutex_) == 0);
        }
    }

    if (numberHandlersReadyToGo > 0)
    {
        {
            EXIT_UNLESS(pthread_mutex_lock(ts->handlers_.triggerOrDoneMutex_) == 0);
            assert(ts->handlers_.numWaiting_ <= ts->handlers_.n_);
            EXIT_UNLESS(numberHandlersReadyToGo <= ts->handlers_.numWaiting_);
            ts->handlers_.numWaiting_ -= numberHandlersReadyToGo;
            EXIT_UNLESS(pthread_cond_broadcast(&ts->handlers_.triggerInterrupts_) == 0);
            EXIT_UNLESS(pthread_mutex_unlock(ts->handlers_.triggerOrDoneMutex_) == 0);
        }
    }
    return numberHandlersReadyToGo;
}

TsLog *testIntrinsicsSync(void)
{
    TR_ENTRY;
    TestSystem *ts = self();

    printf("Waiting for interrupts to be simulated - ");
    // trigger interrupts and wait until all are handled
    int numberOfHandlersTriggered = triggerPendingInterrupts();
    while (numberOfHandlersTriggered) {
            {
                EXIT_UNLESS(pthread_mutex_lock(ts->handlers_.triggerOrDoneMutex_) == 0);
                int e = 0;
                assert(ts->handlers_.numWaiting_ <= ts->handlers_.n_);
                while (ts->handlers_.numWaiting_ != ts->handlers_.n_)
                {
                    e = pthread_cond_wait(&ts->handlers_.doneInterrupts_, ts->handlers_.triggerOrDoneMutex_); // unlocks (allows all triggered handlers to run) then locks triggerOrDoneMutex_
                }
                assert(e == 0);
                EXIT_UNLESS(pthread_mutex_unlock(ts->handlers_.triggerOrDoneMutex_) == 0);
            }
        numberOfHandlersTriggered = triggerPendingInterrupts();
    }

    printf("done\n");
    TR_EXIT(0);

    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->expected_.mutex_) == 0);
        int numUnfulfilledExpectations = ts->expected_.n_;
        if (numUnfulfilledExpectations != 0)
        {
            tslog("%d unfulfilled expectation%s:", numUnfulfilledExpectations, numUnfulfilledExpectations > 1 ? "s" : "");
            //    multiset<tuple<Expected, uint32_t, uint32_t> > expected; // address, value - value == 0 if WriteAny or ReadAny
            for (int i = 0; i < ts->expected_.n_; i++)
            {
                switch (ts->expected_.i_[i].operation_)
                {
                case TsExpectedRead:
                    tslog("test_read(0x%06x, %u);", ts->expected_.i_[i].address_, ts->expected_.i_[i].value_);
                    break;
                case TsExpectedReadAny:
                    tslog("test_read(0x%06x);", ts->expected_.i_[i].address_);
                    break;
                case TsExpectedWrite:
                    tslog("test_write(0x%06x, %u);", ts->expected_.i_[i].address_, ts->expected_.i_[i].value_);
                    break;
                case TsExpectedWriteAny:
                    tslog("test_write(0x%06x);", ts->expected_.i_[i].address_);
                    break;
                default:
                    assert(!"expectations corrupt");
                    break;
                }
            }
        }
        ts->expected_.n_ = 0;
        EXIT_UNLESS(pthread_mutex_unlock(&ts->expected_.mutex_) == 0);
    }
    return &ts->log_; // log cleared by caller
}

void testIntrinsicsExpectRead(size_t address, uint32_t value)
{
    TestSystem *ts = self();
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->expected_.mutex_) == 0);
        extend(&ts->expected_, sizeof ts->expected_.i_[0]);
        ts->expected_.i_[ts->expected_.n_++] = (struct TsExpectedItem){TsExpectedRead, address, value};
        EXIT_UNLESS(pthread_mutex_unlock(&ts->expected_.mutex_) == 0);
    }
}

void testIntrinsicsExpectReadAnyValue(size_t address)
{
    TestSystem *ts = self();
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->expected_.mutex_) == 0);
        extend(&ts->expected_, sizeof ts->expected_.i_[0]);
        ts->expected_.i_[ts->expected_.n_++] = (struct TsExpectedItem){TsExpectedReadAny, address, 0u};
        EXIT_UNLESS(pthread_mutex_unlock(&ts->expected_.mutex_) == 0);
    }
}

void testIntrinsicsExpectWrite(size_t address, uint32_t value)
{
    TestSystem *ts = self();
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->expected_.mutex_) == 0);
        extend(&ts->expected_, sizeof ts->expected_.i_[0]);
        ts->expected_.i_[ts->expected_.n_++] = (struct TsExpectedItem){TsExpectedWrite, address, value};
        EXIT_UNLESS(pthread_mutex_unlock(&ts->expected_.mutex_) == 0);
    }
}

void testIntrinsicsExpectWriteAnyValue(size_t address)
{
    TestSystem *ts = self();
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->expected_.mutex_) == 0);
        extend(&ts->expected_, sizeof ts->expected_.i_[0]);
        ts->expected_.i_[ts->expected_.n_++] = (struct TsExpectedItem){TsExpectedWriteAny, address, 0u};
        EXIT_UNLESS(pthread_mutex_unlock(&ts->expected_.mutex_) == 0);
    }
}

void testIntrinsicsSetMemory(size_t address, uint32_t value)
{
    TestSystem *ts = self();
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->memory_.mutex_) == 0);
        int i = 0;
        for (; i < ts->memory_.n_; i++)
        {
            if (ts->memory_.i_[i].address_ == address)
            {
                ts->memory_.i_[i].value_ = value;
                break;
            }
        }
        if (i == ts->memory_.n_)
        {
            extend(&ts->memory_, sizeof ts->memory_.i_[0]);
            ts->memory_.i_[ts->memory_.n_++] = (struct TsMemoryItem){address, value};
        }
        EXIT_UNLESS(pthread_mutex_unlock(&ts->memory_.mutex_) == 0);
    }
}

bool testIntrinsicsTriggerInterrupt(uint32_t intId)
{
    TestSystem *ts = self();
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->scheduled_.mutex_) == 0);
        extend(&ts->scheduled_, sizeof ts->scheduled_.i_[0]);
        ts->scheduled_.i_[ts->scheduled_.n_++] = intId;
        EXIT_UNLESS(pthread_mutex_unlock(&ts->scheduled_.mutex_) == 0);
    }
    return true;
}

bool testIntrinsicsTriggerInterruptNamed(char const *s)
{
    int i = 0;
    for (; i < sizeof lut / sizeof lut[0]; i++)
    {
        if (strcmp(lut[i].name, s) == 0)
        {
            testIntrinsicsTriggerInterrupt(lut[i].number_);
            break;
        }
    }
    if (i == sizeof lut / sizeof lut[0])
    {
        tslog("Unable to simulate an interrupt named %s", s);
        return false;
    }
    return true;
}

void testIntrinsicsRunWaiting()
{
    (void) triggerPendingInterrupts();
}

void extend(void *collection, size_t itemSize)
{
    TsScheduledInterrupts *c = (TsScheduledInterrupts *)collection;

    if (c->n_ == c->e_)
    {
        int newSize = c->e_ + 4;
        void *newCollection = vm_reallocate(c->i_, newSize * itemSize);
        c->i_ = newCollection;
        c->e_ = newSize;
    }
}

static void destroy(void) // never gets called - call from GC?
{
    TsInterruptHandlers *tsi = &self()->handlers_;

    // kill
    // wait for done
    for (int i = 0; i < tsi->n_; i++)
    {
        pthread_t *th = &tsi->i_[i].t_;
        (void) pthread_join(*th, 0); // no results
    }
    // todo: free all the collections
}
