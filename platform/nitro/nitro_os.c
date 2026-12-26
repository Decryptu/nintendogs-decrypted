#include "nitro/os.h"
#include "platform_app.h"

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#endif

/* DS ARM9 tick clock = 33,513,982 Hz / 64 = 523,655.96875 Hz */
#define DS_TICKS_PER_SEC 523656ULL
#define MAIN_ARENA_SIZE  (4u * 1024u * 1024u) /* 4 MiB DS main RAM */

static BOOL g_os_inited = FALSE;
static uint64_t g_tick_origin_us = 0;

static OSIrqFunction g_irq_handlers[32] = {0};
static OSIrqMask g_irq_mask = 0;
static OSIrqMask g_irq_check_flags = 0;
static BOOL g_irq_master_enable = FALSE;

static uint8_t *g_main_arena_buf = NULL;
static void *g_main_arena_lo = NULL;
static void *g_main_arena_hi = NULL;
static OSHeapHandle g_current_heaps[OS_ARENA_MAX] = {0};

static OSThread g_main_thread = {0, 16, NULL, NULL, TRUE};
static OSThread *g_current_thread = &g_main_thread;
static u32 g_next_thread_id = 1;

void OS_Init(void) {
    if (g_os_inited) {
        return;
    }
    g_os_inited = TRUE;
    g_tick_origin_us = platform_time_us();
    if (!g_main_arena_buf) {
        g_main_arena_buf = (uint8_t *)calloc(1, MAIN_ARENA_SIZE);
        g_main_arena_lo = g_main_arena_buf;
        g_main_arena_hi = g_main_arena_buf ? (g_main_arena_buf + MAIN_ARENA_SIZE) : NULL;
    }
}

void OS_InitTick(void) {
    if (g_tick_origin_us == 0) {
        g_tick_origin_us = platform_time_us();
    }
}

OSTick OS_GetTick(void) {
    uint64_t elapsed_us = platform_time_us() - g_tick_origin_us;
    return (OSTick)((elapsed_us * DS_TICKS_PER_SEC) / 1000000ULL);
}

u64 OS_TicksToMilliSeconds(OSTick ticks) {
    return (ticks * 1000ULL) / DS_TICKS_PER_SEC;
}

OSTick OS_MilliSecondsToTicks(u64 msec) {
    return (OSTick)((msec * DS_TICKS_PER_SEC) / 1000ULL);
}

void OS_SetIrqFunction(OSIrqMask intrBit, OSIrqFunction function) {
    for (int i = 0; i < 32; ++i) {
        if (intrBit & (1u << i)) {
            g_irq_handlers[i] = function;
        }
    }
}

OSIrqMask OS_EnableIrqMask(OSIrqMask intr) {
    OSIrqMask prev = g_irq_mask;
    g_irq_mask |= intr;
    return prev;
}

OSIrqMask OS_DisableIrqMask(OSIrqMask intr) {
    OSIrqMask prev = g_irq_mask;
    g_irq_mask &= ~intr;
    return prev;
}

BOOL OS_EnableIrq(void) {
    BOOL prev = g_irq_master_enable;
    g_irq_master_enable = TRUE;
    return prev;
}

BOOL OS_DisableIrq(void) {
    BOOL prev = g_irq_master_enable;
    g_irq_master_enable = FALSE;
    return prev;
}

BOOL OS_RestoreIrq(BOOL enable) {
    BOOL prev = g_irq_master_enable;
    g_irq_master_enable = enable ? TRUE : FALSE;
    return prev;
}

void OS_SetIrqCheckFlag(OSIrqMask intr) {
    g_irq_check_flags |= intr;
}

void OS_ClearIrqCheckFlag(OSIrqMask intr) {
    g_irq_check_flags &= ~intr;
}

void OS_HostSignalVBlank(void) {
    g_irq_check_flags |= OS_IE_V_BLANK;
    if (g_irq_master_enable && (g_irq_mask & OS_IE_V_BLANK) && g_irq_handlers[0]) {
        g_irq_handlers[0]();
    }
}

void OS_HostSignalHBlank(void) {
    g_irq_check_flags |= OS_IE_H_BLANK;
    if (g_irq_master_enable && (g_irq_mask & OS_IE_H_BLANK) && g_irq_handlers[1]) {
        g_irq_handlers[1]();
    }
}

void OS_WaitIrq(BOOL clear, OSIrqMask irqFlags) {
    if (clear) {
        g_irq_check_flags &= ~irqFlags;
    }
    if ((irqFlags & OS_IE_V_BLANK) && (g_irq_check_flags & OS_IE_V_BLANK) == 0) {
        OS_HostSignalVBlank();
    }
    g_irq_check_flags &= ~irqFlags;
}

void OS_WaitVBlankIntr(void) {
    OS_WaitIrq(TRUE, OS_IE_V_BLANK);
}

void OS_InitMutex(OSMutex *mutex) {
    if (!mutex) {
        return;
    }
    memset(mutex, 0, sizeof(*mutex));
#ifdef _WIN32
    InitializeCriticalSection((CRITICAL_SECTION *)mutex->lock_storage);
    mutex->lock_init = TRUE;
#else
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init((pthread_mutex_t *)mutex->lock_storage, &attr);
    pthread_mutexattr_destroy(&attr);
    mutex->lock_init = TRUE;
#endif
}

void OS_LockMutex(OSMutex *mutex) {
    if (!mutex) {
        return;
    }
    if (mutex->lock_init) {
#ifdef _WIN32
        EnterCriticalSection((CRITICAL_SECTION *)mutex->lock_storage);
#else
        pthread_mutex_lock((pthread_mutex_t *)mutex->lock_storage);
#endif
    }
    mutex->lock_count++;
}

void OS_UnlockMutex(OSMutex *mutex) {
    if (!mutex) {
        return;
    }
    if (mutex->lock_count > 0) {
        mutex->lock_count--;
    }
    if (mutex->lock_init) {
#ifdef _WIN32
        LeaveCriticalSection((CRITICAL_SECTION *)mutex->lock_storage);
#else
        pthread_mutex_unlock((pthread_mutex_t *)mutex->lock_storage);
#endif
    }
}

BOOL OS_TryLockMutex(OSMutex *mutex) {
    if (!mutex) {
        return FALSE;
    }
    if (mutex->lock_init) {
#ifdef _WIN32
        if (!TryEnterCriticalSection((CRITICAL_SECTION *)mutex->lock_storage)) {
            return FALSE;
        }
#else
        if (pthread_mutex_trylock((pthread_mutex_t *)mutex->lock_storage) != 0) {
            return FALSE;
        }
#endif
    }
    mutex->lock_count++;
    return TRUE;
}

void *OS_GetMainArenaLo(void) {
    if (!g_os_inited) {
        OS_Init();
    }
    return g_main_arena_lo;
}

void *OS_GetMainArenaHi(void) {
    if (!g_os_inited) {
        OS_Init();
    }
    return g_main_arena_hi;
}

void OS_SetMainArenaLo(void *lo) {
    g_main_arena_lo = lo;
}

void OS_SetMainArenaHi(void *hi) {
    g_main_arena_hi = hi;
}

void *OS_InitAlloc(OSArenaId id, void *arenaStart, void *arenaEnd, int maxHeaps) {
    (void)id;
    (void)arenaEnd;
    (void)maxHeaps;
    return arenaStart;
}

OSHeapHandle OS_CreateHeap(OSArenaId id, void *start, void *end) {
    (void)id;
    (void)start;
    (void)end;
    return 0;
}

OSHeapHandle OS_SetCurrentHeap(OSArenaId id, OSHeapHandle heap) {
    if (id < 0 || id >= OS_ARENA_MAX) {
        return -1;
    }
    OSHeapHandle prev = g_current_heaps[id];
    g_current_heaps[id] = heap;
    return prev;
}

void *OS_AllocFromHeap(OSArenaId id, OSHeapHandle heap, u32 size) {
    (void)id;
    (void)heap;
    return calloc(1, size > 0 ? size : 1);
}

void OS_FreeToHeap(OSArenaId id, OSHeapHandle heap, void *ptr) {
    (void)id;
    (void)heap;
    free(ptr);
}

void OS_InitThread(void) {
    g_current_thread = &g_main_thread;
}

OSThread *OS_GetCurrentThread(void) {
    return g_current_thread;
}

void OS_CreateThread(OSThread *thread, void (*func)(void *), void *arg, void *stack, u32 stackSize, u32 prio) {
    (void)stack;
    (void)stackSize;
    if (!thread) {
        return;
    }
    thread->id = g_next_thread_id++;
    thread->priority = prio;
    thread->entry = func;
    thread->arg = arg;
    thread->active = FALSE;
}

BOOL OS_SetThreadPriority(OSThread *thread, u32 prio) {
    if (!thread) {
        return FALSE;
    }
    thread->priority = prio;
    return TRUE;
}

u32 OS_GetThreadPriority(const OSThread *thread) {
    return thread ? thread->priority : 0;
}

void OS_WakeupThreadDirect(OSThread *thread) {
    if (thread) {
        thread->active = TRUE;
    }
}

void OS_SleepThread(OSThreadQueue *queue) {
    (void)queue;
}

void OS_WakeupThread(OSThreadQueue *queue) {
    (void)queue;
}
