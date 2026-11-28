#ifndef SDK_EEKERNEL_H
#define SDK_EEKERNEL_H

#include "sdk/eetypes.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    s32 status;
    void (*func)(void*);
    void* stack;
    s32 stack_size;
    void* gp_reg;
    s32 initial_priority;
    s32 current_priority;
    u32 attr;
    u32 option;
    s32 wait_type;
    s32 wait_id;
    s32 wakeup_count;
} ThreadParam;

typedef struct {
    s32 count;
    s32 max_count;
    s32 init_count;
    s32 num_wait_threads;
    u32 attr;
    u32 option;
} SemaParam;

void ResetEE(u32 reset_flag);
void SetGsCrt(s16 interlace, s16 pal_ntsc, s16 field);
void Exit(s32 exit_code);
void LoadExecPS2(const char* filename, s32 argc, char** argv);
void ExecPS2(void* entry, void* gp, s32 argc, char** argv);

s32 AddIntcHandler(s32 cause, s32 (*handler)(s32), s32 next);
s32 RemoveIntcHandler(s32 cause, s32 handler_id);
s32 AddDmacHandler(s32 channel, s32 (*handler)(s32), s32 next);
s32 RemoveDmacHandler(s32 channel, s32 handler_id);
s32 _EnableIntc(s32 cause);
s32 _DisableIntc(s32 cause);
s32 _EnableDmac(s32 channel);
s32 _DisableDmac(s32 channel);
s32 iEnableIntc(s32 cause);
s32 iDisableIntc(s32 cause);
s32 iEnableDmac(s32 channel);
s32 iDisableDmac(s32 channel);

s32 CreateThread(ThreadParam* param);
s32 DeleteThread(s32 thread_id);
s32 StartThread(s32 thread_id, void* arg);
void ExitThread(void);
void ExitDeleteThread(void);
s32 TerminateThread(s32 thread_id);
s32 ChangeThreadPriority(s32 thread_id, s32 priority);
s32 RotateThreadReadyQueue(s32 priority);
s32 ReleaseWaitThread(s32 thread_id);
s32 GetThreadId(void);
s32 ReferThreadStatus(s32 thread_id, ThreadParam* info);
s32 SleepThread(void);
s32 WakeupThread(s32 thread_id);
s32 iWakeupThread(s32 thread_id);
s32 CancelWakeupThread(s32 thread_id);
s32 SuspendThread(s32 thread_id);
s32 ResumeThread(s32 thread_id);

s32 CreateSema(SemaParam* param);
s32 DeleteSema(s32 sema_id);
s32 SignalSema(s32 sema_id);
s32 iSignalSema(s32 sema_id);
s32 WaitSema(s32 sema_id);
s32 PollSema(s32 sema_id);
s32 ReferSemaStatus(s32 sema_id, SemaParam* info);

void FlushCache(s32 mode);
u64 GsGetIMR(void);
s32 Deci2Call(s32 func, u32* param);

#ifdef __cplusplus
}
#endif

#endif /* SDK_EEKERNEL_H */
