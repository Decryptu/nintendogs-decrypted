#ifndef NINTENDOGS_NITRO_OS_H
#define NINTENDOGS_NITRO_OS_H

#include "nitro/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* IRQ bitmasks matching DS hardware IE/IF registers */
#define OS_IE_V_BLANK   (1u << 0)
#define OS_IE_H_BLANK   (1u << 1)
#define OS_IE_V_COUNT   (1u << 2)
#define OS_IE_TIMER0    (1u << 3)
#define OS_IE_TIMER1    (1u << 4)
#define OS_IE_TIMER2    (1u << 5)
#define OS_IE_TIMER3    (1u << 6)
#define OS_IE_DMA0      (1u << 8)
#define OS_IE_DMA1      (1u << 9)
#define OS_IE_DMA2      (1u << 10)
#define OS_IE_DMA3      (1u << 11)
#define OS_IE_KEY       (1u << 12)
#define OS_IE_FIFO_SEND (1u << 17)
#define OS_IE_FIFO_RECV (1u << 18)
#define OS_IE_CARD_DATA (1u << 19)
#define OS_IE_GXFIFO    (1u << 21)

typedef u32 OSIrqMask;
typedef void (*OSIrqFunction)(void);
typedef u64 OSTick;
typedef s32 OSHeapHandle;

typedef enum OSArenaId {
    OS_ARENA_MAIN = 0,
    OS_ARENA_MAIN_SUBPRIV = 1,
    OS_ARENA_MAINEX = 2,
    OS_ARENA_ITCM = 3,
    OS_ARENA_DTCM = 4,
    OS_ARENA_SHARED = 5,
    OS_ARENA_WRAM_MAIN = 6,
    OS_ARENA_WRAM_SUB = 7,
    OS_ARENA_MAX = 8
} OSArenaId;

typedef struct OSMutex {
    u64 lock_storage[12];
    BOOL lock_init;
    u32 lock_count;
} OSMutex;

typedef struct OSThread {
    u32 id;
    u32 priority;
    void (*entry)(void *);
    void *arg;
    BOOL active;
} OSThread;

typedef struct OSThreadQueue {
    OSThread *head;
    OSThread *tail;
} OSThreadQueue;

/* Initialization & Ticks */
void OS_Init(void);
void OS_InitTick(void);
OSTick OS_GetTick(void);
u64 OS_TicksToMilliSeconds(OSTick ticks);
OSTick OS_MilliSecondsToTicks(u64 msec);

/* Interrupts & VBlank */
void OS_SetIrqFunction(OSIrqMask intrBit, OSIrqFunction function);
OSIrqMask OS_EnableIrqMask(OSIrqMask intr);
OSIrqMask OS_DisableIrqMask(OSIrqMask intr);
BOOL OS_EnableIrq(void);
BOOL OS_DisableIrq(void);
BOOL OS_RestoreIrq(BOOL enable);
void OS_SetIrqCheckFlag(OSIrqMask intr);
void OS_ClearIrqCheckFlag(OSIrqMask intr);
void OS_WaitIrq(BOOL clear, OSIrqMask irqFlags);
void OS_WaitVBlankIntr(void);

/* Trigger a simulated VBlank/HBlank tick from the host platform loop. */
void OS_HostSignalVBlank(void);
void OS_HostSignalHBlank(void);

/* Mutexes */
void OS_InitMutex(OSMutex *mutex);
void OS_LockMutex(OSMutex *mutex);
void OS_UnlockMutex(OSMutex *mutex);
BOOL OS_TryLockMutex(OSMutex *mutex);

/* Arenas & Heaps */
void *OS_GetMainArenaLo(void);
void *OS_GetMainArenaHi(void);
void OS_SetMainArenaLo(void *lo);
void OS_SetMainArenaHi(void *hi);
void *OS_InitAlloc(OSArenaId id, void *arenaStart, void *arenaEnd, int maxHeaps);
OSHeapHandle OS_CreateHeap(OSArenaId id, void *start, void *end);
OSHeapHandle OS_SetCurrentHeap(OSArenaId id, OSHeapHandle heap);
void *OS_AllocFromHeap(OSArenaId id, OSHeapHandle heap, u32 size);
void OS_FreeToHeap(OSArenaId id, OSHeapHandle heap, void *ptr);

/* Threads (minimal bring-up shim) */
void OS_InitThread(void);
OSThread *OS_GetCurrentThread(void);
void OS_CreateThread(OSThread *thread, void (*func)(void *), void *arg, void *stack, u32 stackSize, u32 prio);
BOOL OS_SetThreadPriority(OSThread *thread, u32 prio);
u32 OS_GetThreadPriority(const OSThread *thread);
void OS_WakeupThreadDirect(OSThread *thread);
void OS_SleepThread(OSThreadQueue *queue);
void OS_WakeupThread(OSThreadQueue *queue);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_NITRO_OS_H */
