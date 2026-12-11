#include "sdk/eetypes.h"

typedef unsigned int u128 __attribute__((mode(TI)));

typedef struct Vec4 {
    f32 x;
    f32 y;
    f32 z;
    f32 w;
} __attribute__((aligned(16))) Vec4;

typedef struct NodeMat {
    u8 pad0[0x160];
    Vec4 pos;
    Vec4 rot;
    Vec4 scale;
    u8 pad1[0x1C0 - 0x190];
    Vec4 vel;
} NodeMat;

void func_002028C0(void* amx, s32 param, s32* out);
void func_00202AC0(char* dst, s32 src);
s32 func_00190598(const char* str);
void func_00193C18(void* node, s32 hash, s32 vis);

void func_00102018(s32 a0, s32 a1, s32 a2, s32 a3);
void func_00102158(s32 a0, s32 a1, s32 a2);
s32 func_00102160(s32 a0, s32 a1);
s32 func_001021E8(s32 a0, s32 a1);

void func_00104328(void* amx, s32 param, void** out);
void func_001042D8(void* amx, s32 param, Vec4** out);
void func_00104380(void* amx, s32 param, void** out);

void func_001005B8(s32 actor, void* out);
void func_00100618(s32 actor, void* out);
void func_00100570(u8* actor, Vec4* out);
void func_00100588(u8* actor, Vec4* in, s32 a2);
s32 func_00100798(u8* actor, s32 bone, void* out);

f32 func_001D9DA0(Vec4* v);
void func_001D9D30(u8* dst, u8* a, u8* b);
void func_0012B068(u8* node);
void func_00127088(void* skel, s32 bone, void* out);

s32 SetParentedObjVis(void* amx, s32* params) {
    char buf[0x80];
    s32 strPtr;
    u8* actor = (u8*)params[1];
    s32 hash;

    func_002028C0(amx, params[2], &strPtr);
    func_00202AC0(buf, strPtr);
    hash = func_00190598(buf);
    func_00193C18(*(void**)(actor + 0x18C), hash, params[3]);
    return hash;
}

s32 TrackBoneBegin(void* amx, s32* params) {
    func_00102018(params[1], params[2], params[3], params[4]);
    return 0;
}

s32 TrackBoneUpdate(void* amx, s32* params) {
    func_00102158(params[1], params[2], params[3]);
    return 0;
}

s32 TrackBoneEnd(void* amx, s32* params) {
    return func_00102160(params[1], params[2]);
}

s32 GetDirection(void* amx, s32* params) {
    void* out;
    func_00104328(amx, params[2], &out);
    func_001005B8(params[1], out);
    return 0;
}

s32 GetRightDirection(void* amx, s32* params) {
    void* out;
    func_00104328(amx, params[2], &out);
    func_00100618(params[1], out);
    return 0;
}

s32 GetAnimVelocity(void* amx, s32* params) {
    u8* actor = (u8*)params[1];
    u8* node = *(u8**)(actor + 0x18C);
    u8* mat = *(u8**)(node + 0x48);
    f32 len = func_001D9DA0((Vec4*)(mat + 0x1C0));
    return *(s32*)&len;
}

s32 ApplyAnimVelocity(void* amx, s32* params) {
    Vec4 rot;
    u8* actor = (u8*)params[1];
    u8* node = *(u8**)(actor + 0x18C);
    u8* mat = *(u8**)(node + 0x48);

    func_001D9D30(mat + 0x160, mat + 0x1C0, mat + 0x160);
    func_001D9D30(*(u8**)(node + 0x48) + 0x160, actor + 0x40, *(u8**)(node + 0x48) + 0x160);
    *(Vec4*)(actor + 0x20) = *(Vec4*)(*(u8**)(node + 0x48) + 0x160);
    func_00100570(actor, &rot);
    rot.y += -rot.y * 0.125f;
    func_00100588(actor, &rot, 1);
    return 0;
}

s32 PlayControl(void* amx, s32* params) {
    u8* actor = (u8*)params[1];
    u8* node = *(u8**)(actor + 0x18C);
    u8* mat;

    func_0012B068(node);
    mat = *(u8**)(node + 0x48);
    *(Vec4*)(actor + 0x30) = *(Vec4*)(mat + 0x170);
    *(Vec4*)(actor + 0x20) = *(Vec4*)(mat + 0x160);
    return *(s32*)(actor + 0x64);
}

s32 SetActorScale(void* amx, s32* params) {
    u128* scale;
    u8* node = *(u8**)((u8*)params[1] + 0x18C);

    func_001042D8(amx, params[2], (Vec4**)&scale);
    *(u128*)(*(u8**)(node + 0x48) + 0x180) = *scale;
    return 0;
}

s32 IsTrackingBone(void* amx, s32* params) {
    return func_001021E8(params[1], 0);
}

s32 SetObjectAnim(void* amx, s32* params) {
    return 0;
}

s32 GetWorldBoneMatrix(void* amx, s32* params) {
    void* out;
    u8* actor = (u8*)params[1];
    if (actor != NULL) {
        void* skel = *(void**)(actor + 0x120);
        func_00104380(amx, params[2], &out);
        func_00127088(skel, params[2], out);
    }
    return 0;
}

s32 GetWorldBonePosition(void* amx, s32* params) {
    void* out;
    u8* actor = (u8*)params[1];
    s32 ret = 0;
    if (actor != NULL) {
        func_00104328(amx, params[3], &out);
        ret = func_00100798(actor, params[2], out);
    }
    return ret;
}
