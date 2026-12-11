#include "sdk/eetypes.h"

typedef struct ActorObj {
    u8 pad0[0xD50];
    f32 unk_D50;
    f32 unk_D54;
    u8 pad_D58[0xD60 - 0xD58];
    s16 state;
    s16 superState;
    s16 prevState;
    u8 pad1[0xF54 - 0xD66];
    u8* info;
    s32 unk_F58;
    s32 targetID;
    u8 pad2[0xF64 - 0xF60];
    u8* superInfo;
    u8 pad3[0xF70 - 0xF68];
} ActorObj;

typedef struct Actor {
    u8 pad0[0x170];
    void* unk_170;
    u8 pad_174[0x17C - 0x174];
    ActorObj* obj;
    union {
        u64 flags_180;
        struct {
            u32 unk_180;
            u32 charFlags;
        } s;
    } u;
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

extern ActorPool D_419180;
extern GameState* D_00418914 __attribute__((section(".data")));

extern const char D_003A3C00[];
extern u8 D_00418380[];
extern s32 D_00418390 __attribute__((section(".data")));
extern s32 D_00418394 __attribute__((section(".data")));
extern s32 D_00418398 __attribute__((section(".data")));
extern s32 D_0041839C __attribute__((section(".data")));
extern f32 D_004183A0 __attribute__((section(".data")));
extern s32 D_0041658C __attribute__((section(".data")));

typedef struct Vec4 {
    f32 x, y, z, w;
} Vec4;

typedef struct UnkNode {
    u8 pad[0xC];
    void* unk_C;
} UnkNode;

s32 func_00100540(Actor* actor, Vec4* out);
f32 func_00100688(Actor* actor);
s32 func_00100798(Actor* actor, s32 hash, Vec4* out);
f32 func_00100838(Actor* actor);
s32 func_00100880(void* a, void* b, f32 f1, f32 f2);
s32 func_00100BC8(void* a, void* b, f32 f);
s32 func_00101F88(void* a, void* b, f32 f);
f32 func_0010E528(Vec4* a, Vec4* b, f32 f1, f32 f2, f32 dist);
s32 func_0010EF58(s32 a, s32 b);
UnkNode* func_0010FDA8(void* p);
s32 func_0012DAA8(void* player);
s32 func_001368D0(void* player);
void func_0017C418(s32 arg0, s32 arg1, s32 arg2);
s32 func_0017DBE0(Vec4* pos);
void func_001D9D48(Vec4* a, Vec4* b, Vec4* out);
void func_00201140(s32 arg0, const char* arg1, s32 arg2);
void func_002028C0(void* amx, s32 param, f32** out);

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
        actor->u.s.charFlags |= (u32)params[2];
    } else {
        actor = (Actor*)params[1];
        actor->u.s.charFlags &= ~(u32)params[2];
    }
    return 0;
}

s32 GetCharFlags(void* amx, s32* params) {
    return ((Actor*)params[1])->u.s.charFlags;
}

s32 SetSuperState(void* amx, s32* params) {
    Actor* actor = (Actor*)params[1];
    ActorObj* obj = actor->obj;
    if (params[2] != obj->superState) {
        if (params[2] == 2) {
            *(u32*)((u8*)actor + 0x184) &= ~1U;
        }
        if (obj->superState == 2) {
            obj->unk_D54 = (f32)*(s32*)(obj->superInfo + 4);
        }
        obj->superState = (s16)params[2];
    }
    return 0;
}

s32 GetPlayerCount(void* amx, s32* params) {
    return D_419180.count;
}

s32 GetPlayerID(void* amx, s32* params) {
    s32 id = 0;
    s32 i = 0;
    for (i = 0; i < D_419180.count; i++) {
        if (*(s32*)(D_419180.actors[i].superInfo + 8) == 1) {
            id = *(s32*)(D_419180.actors[i].info + 0x64);
        }
    }
    return id;
}

s32 GetPlayerWeapon(void* amx, s32* params) {
    return func_001368D0(D_00418914->player);
}

s32 GetActorFromIndex(void* amx, s32* params) {
    return (s32)D_419180.actors[params[1]].info;
}

s32 GetActorType(void* amx, s32* params) {
    return *(s32*)(((Actor*)params[1])->obj->info + 0xC);
}

s32 GetActorRef(void* amx, s32* params) {
    return *(s32*)(((Actor*)params[1])->obj->info + 0x0);
}

s32 GetClassIDCount(void* amx, s32* params) {
    s32 count = 0;
    s32 i;
    for (i = 0; i < D_419180.count; i++) {
        if (*(s32*)(D_419180.actors[i].superInfo + 8) == params[1]) {
            count++;
        }
    }
    return count;
}

s32 IsPlayerHanging(void* amx, s32* params) {
    return func_0012DAA8(D_00418914->player);
}

s32 DropObject(void* amx, s32* params) {
    func_0017C418(params[1], params[2], params[3]);
    return 0;
}

void func_00103640(s32 arg0) {
    func_00201140(arg0, D_003A3C00, -1);
}

s32 CanSee(void* amx, s32* params) {
    f32 range = 7000.0f;
    f32 angle = 0.0f;
    s32 ret;

    if (params[0] >= 12) {
        range = *(f32*)&params[3];
        if (params[0] >= 16) {
            angle = *(f32*)&params[4];
        }
    }

    ret = func_00100880((void*)params[1], (void*)params[2], range, angle);
    if (ret != 0) {
        D_00418394 = 300;
        *(s32*)(D_00418380 + 0xC) = *(s32*)((u8*)params[1] + 0x64);
        D_0041839C = ret;
    }
    return ret;
}

s32 CanSeeJitter(void* amx, s32* params) {
    return func_00100BC8((void*)params[1], (void*)params[2], *(f32*)&params[3]);
}

s32 IsActorFacing(void* amx, s32* params) {
    return func_00101F88((void*)params[1], (void*)params[2], *(f32*)&params[3]);
}

s32 CanHear(void* amx, s32* params) {
    Vec4 posA;
    Vec4 posB;
    Vec4 tmpVec;
    Vec4 headA;
    Vec4 headB;
    Actor* a = (Actor*)params[1];
    Actor* b = (Actor*)params[2];
    f32 dist = 3072.0f;
    f32 minVol = 0.25f;
    f32 level;
    s32 rA;
    s32 rB;
    s32 res;

    if ((u32)params[0] >= 16) {
        minVol = *(f32*)&params[4];
        dist = *(f32*)&params[3];
    }

    func_00100540(a, &posA);
    func_00100540(b, &posB);
    rA = func_0017DBE0(&posA);
    rB = func_0017DBE0(&posB);

    if (!func_0010EF58(rA, rB)) {
        level = 0.0f;
    } else {
        func_001D9D48(&posA, &posB, &tmpVec);
        level = func_00100688(b);
        if (level > 0.0f) {
            f32 f21 = 0.0f;
            f32 f22 = 0.0f;
            if (!func_00100798(a, 0x733C37, &headA)) {
                headA = posA;
                f22 = func_00100838(a);
            }
            if (!func_00100798(b, 0x733C37, &headB)) {
                headB = posB;
                f21 = func_00100838(b);
            }
            level *= func_0010E528(&headA, &headB, f22, f21, dist);
        }
    }

    res = (minVol <= level) ? 1 : 0;
    if (level != 0.0f) {
        D_004183A0 = level;
        D_00418390 = *(s32*)((u8*)a + 0x64);
        D_00418398 = 300;
    }
    return res;
}

s32 IsTarget(void* amx, s32* params) {
    Actor* actor = (Actor*)params[1];
    return actor->obj->targetID == params[2];
}

s32 IsEnemyOf(void* amx, s32* params) {
    Actor* a = (Actor*)params[1];
    Actor* b = (Actor*)params[2];
    ActorObj* objB = b->obj;
    ActorObj* objA = a->obj;
    s32 typeA;
    s32 typeB;
    s32* pA;
    s32* pB;
    u64 mask = ((((u64)0x8500 << 20) | 0x9000ULL) << 22);
    u64 val = ((((u64)0x8004 << 16) | 0x8000ULL) << 19);

    if (objB->superState == 2) {
        return 0;
    }
    if ((b->u.flags_180 & mask) != val) {
        return 0;
    }

    typeB = *(s32*)(objB->superInfo + 8);
    if (typeB == 1 && (D_0041658C & 1)) {
        return 0;
    }

    typeA = *(s32*)(objA->superInfo + 8);
    if (typeA == 2 || typeA == 0 || typeA == 4 ||
        typeB == 2 || typeB == 0 || typeB == 4) {
        return 0;
    }

    if (typeA != typeB) {
        return 1;
    }

    pA = (s32*)func_0010FDA8(func_0010FDA8(a->unk_170)->unk_C);
    pB = (s32*)func_0010FDA8(func_0010FDA8(b->unk_170)->unk_C);
    if (*pA == 0x4D) {
        return (*pB != 0x4E) ? 1 : 0;
    }
    return 0;
}

s32 SetVolume(void* amx, s32* params) {
    f32* ptr;
    func_002028C0(amx, params[2], &ptr);
    ((Actor*)params[1])->obj->unk_D50 = *ptr;
    return 0;
}

s32 GetVolume(void* amx, s32* params) {
    return *(s32*)&((Actor*)params[1])->obj->unk_D50;
}

s32 SetLifePoints(void* amx, s32* params) {
    ((Actor*)params[1])->obj->unk_D54 = *(f32*)&params[2];
    return 0;
}

s32 GetLifePoints(void* amx, s32* params) {
    return (s32)((Actor*)params[1])->obj->unk_D54;
}
