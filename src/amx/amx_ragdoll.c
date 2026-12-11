#include "sdk/eetypes.h"

typedef struct ActorObj {
    u8 pad0[0xDB0];
    f32 animSpeed;
} ActorObj;

typedef struct Actor {
    u8 pad0[0x17C];
    ActorObj* obj;
} Actor;

extern const char D_003A3D38[];

s32 func_00101058(s32 a0, s32 a1, s32 a2, s32 a3, f32 f12);
s32 func_00201140(void* amx, const char* msg, s32 a2);

s32 SetAnimationSpeed(void* amx, s32* params) {
    Actor* actor = (Actor*)params[1];
    actor->obj->animSpeed = *(f32*)&params[2];
    return 0;
}

s32 Ragdoll(void* amx, s32* params) {
    return func_00101058(params[1], params[2], 0, 0, 0.0f);
}

s32 func_001040E8(void* amx, s32* params) {
    return func_00201140(amx, D_003A3D38, -1);
}

s32 func_00104110(const char* fmt, ...) {
    return 0;
}
