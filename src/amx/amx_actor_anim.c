#include "sdk/eetypes.h"

typedef struct ActorObj {
    u8 pad0[0xF5C];
    s32 target;
} ActorObj;

typedef struct Actor {
    u8 pad0[0x17C];
    ActorObj* obj;
} Actor;

extern const char D_003A3CA0[];

s32 func_00101B28(void* actor, s32 a1, s32 a2, s32 a3, s32 a4);
s32 func_00100D18(void* actor, s32 a1);
s32 func_001012D8(void* actor, s32 a1, s32 a2, f32 f0);
s32 func_00201140(void* amx, const char* msg, s32 a2);
s32 func_0017B6A8(void* actor, s32 a1, s32 a2, f32 blend);
s32 func_0017B878(void* actor, s32 a1, s32 a2);
s32 func_0017BA18(void* actor);
s32 func_0017B660(void* actor);
s32 func_0017B688(void* actor);

s32 SetTarget(void* amx, s32* params) {
    s32 target = params[2];
    ((Actor*)params[1])->obj->target = target;
    return target;
}

s32 ShootAt(void* amx, s32* params) {
    s32 arg4 = (params[0] < 16) ? 0 : params[4];
    return func_00101B28((void*)params[1], params[2], 0, params[3], arg4);
}

s32 CanShootAt(void* amx, s32* params) {
    return func_00100D18((void*)params[1], params[2]);
}

s32 KillActor(void* amx, s32* params) {
    return func_001012D8((void*)params[1], 0, 0, 0.0f);
}

s32 GetTarget(void* amx, s32* params) {
    return ((Actor*)params[1])->obj->target;
}

s32 HasTarget(void* amx, s32* params) {
    return ((Actor*)params[1])->obj->target != 0;
}

s32 func_00103BF0(void* amx, s32* params) {
    return func_00201140(amx, D_003A3CA0, -1);
}

s32 SetAnimation(void* amx, s32* params) {
    void* actor = (void*)params[1];
    f32 blend = (params[0] < 16) ? 1.0f : *(f32*)&params[4];
    return func_0017B6A8(actor, params[2], params[3], blend);
}

s32 SetOverlayAnimation(void* amx, s32* params) {
    return func_0017B878((void*)params[1], params[2], params[3]);
}

s32 GetAnimation(void* amx, s32* params) {
    return func_0017BA18((void*)params[1]);
}

s32 GetAnimationStatus(void* amx, s32* params) {
    return func_0017B660((void*)params[1]);
}

s32 GetAnimationFrame(void* amx, s32* params) {
    return func_0017B688((void*)params[1]);
}
