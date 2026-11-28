#include "sdk/eetypes.h"

typedef struct ActorObj {
    u8 pad0[0xD54];
    f32 unk_D54;
    u8 pad_D58[0xD60 - 0xD58];
    s16 state;
    s16 superState;
    s16 prevState;
    u8 pad1[0xF54 - 0xD66];
    u8* info;
    u8 pad2[0xF64 - 0xF58];
    u8* superInfo;
    u8 pad3[0xF70 - 0xF68];
} ActorObj;

typedef struct Actor {
    u8 pad0[0x17C];
    ActorObj* obj;
    u8 pad1[0x184 - 0x180];
    u32 charFlags;
} Actor;

typedef struct ActorPool {
    s32 count;
    u8 pad[0xC];
    ActorObj actors[1];
} ActorPool;

typedef struct GameState {
    u8 pad[0x18C];
    void* player;
} GameState;

extern ActorPool D_00419180;
extern GameState* D_00418914;

s32 func_001368D0(void* player);

s32 GetID(void* amx, s32* params) {
    Actor* actor = (Actor*)params[1];
    return *(s32*)(actor->obj->info + 0x64);
}

s32 GetState(void* amx, s32* params) {
    Actor* actor = (Actor*)params[1];
    return actor->obj->state;
}

s32 GetPrevState(void* amx, s32* params) {
    Actor* actor = (Actor*)params[1];
    return actor->obj->prevState;
}

s32 IsPlayer(void* amx, s32* params) {
    Actor* actor = (Actor*)params[1];
    return *(s32*)(actor->obj->superInfo + 8) == 1;
}

s32 GetSuperState(void* amx, s32* params) {
    Actor* actor = (Actor*)params[1];
    return actor->obj->superState;
}

s32 GetSuperID(void* amx, s32* params) {
    Actor* actor = (Actor*)params[1];
    return *(s32*)(actor->obj->superInfo + 8);
}

s32 SetState(void* amx, s32* params) {
    Actor* actor = (Actor*)params[1];
    actor->obj->prevState = actor->obj->state;
    actor->obj->state = (s16)params[2];
    return 0;
}

s32 SetCharFlags(void* amx, s32* params) {
    Actor* actor;
    if (params[3] != 0) {
        actor = (Actor*)params[1];
        actor->charFlags |= (u32)params[2];
    } else {
        actor = (Actor*)params[1];
        actor->charFlags &= ~(u32)params[2];
    }
    return 0;
}

s32 GetCharFlags(void* amx, s32* params) {
    return ((Actor*)params[1])->charFlags;
}
