#include "sdk/eetypes.h"

typedef s32 (*AmxNative)(void* amx, s32* params);

typedef struct AmxNativeEntry {
    AmxNative func;
    u8 pad[0x40 - 4];
} AmxNativeEntry;

typedef struct AmxHeader {
    u8 pad[0x24];
    s32 natives;
} AmxHeader;

typedef struct Amx {
    AmxHeader* base;
    u8 pad[0x78 - 4];
    s32 error;
} Amx;

typedef struct Vec4 {
    u64 lo;
    u64 hi;
} Vec4;

typedef struct PadState {
    u32 held;
    u32 unk_04;
    u32 pressed;
    u8 pad[0x24 - 0xC];
} PadState;

extern s32 D_004183A4;
extern s32 D_4571B0;
extern PadState D_65DC00[];

void func_00104268(void);
void func_001042D8(void* amx, s32 param, Vec4** out);
void func_00104328(void* amx, s32 param, Vec4** out);
void func_00105FF8(char* buf, s32 arg1, s32 arg2);
s32 func_00171180(s32 name);
s32 func_002011F0(void* amx, s32* retval, s32 index, s32 numParams, ...);
s32 func_002028C0(void* amx, s32 param, void* out);
void func_00202AC0(char* dst, void* src);

s32 func_00104380(void* amx, s32 param, void* out) {
    return func_002028C0(amx, param, out);
}

s32 func_001043A0(Amx* amx, s32 index, s32* retval, s32* params) {
    AmxHeader* hdr = amx->base;
    AmxNativeEntry* table = (AmxNativeEntry*)((u8*)hdr + hdr->natives);
    amx->error = 0;
    *retval = table[index].func(amx, params);
    if (D_004183A4 != 0) {
        func_00104268();
    }
    return amx->error;
}

s32 func_00104410(void) {
    return 0;
}

void func_00104418(void* amx, s32* params) {
    char buf[0x20];
    void* ptr = 0;
    func_002028C0(amx, params[1], &ptr);
    func_00202AC0(buf, ptr);
    func_00105FF8(buf, params[2], 1);
}

void func_00104468(void* amx, s32* params) {
    char buf[0x20];
    void* ptr;
    func_002028C0(amx, params[1], &ptr);
    func_00202AC0(buf, ptr);
    func_00105FF8(buf, params[2], 0);
}

s32 GetTick(void* amx, s32* params) {
    s32* out;
    func_002028C0(amx, params[1], &out);
    *out = D_4571B0;
    return *out;
}

s32 GetTime(void* amx, s32* params) {
    s32* out;
    func_002028C0(amx, params[1], &out);
    *out = D_4571B0 / 60;
    return *out;
}

s32 GetUserValue(void* amx, s32* params) {
    return ((s32*)((u8*)params[1] + 0x120))[params[2]];
}

s32 SetUserValue(void* amx, s32* params) {
    ((s32*)((u8*)params[1] + 0x120))[params[2]] = params[3];
    return 0;
}

s32 GetUserValuef(void* amx, s32* params) {
    return ((s32*)((u8*)params[1] + 0x120))[params[2]];
}

s32 SetUserValuef(void* amx, s32* params) {
    ((s32*)((u8*)params[1] + 0x120))[params[2]] = params[3];
    return 0;
}

s32 GetUserVector(void* amx, s32* params) {
    Vec4* out;
    func_00104328(amx, params[3], &out);
    *out = *(Vec4*)((u8*)params[1] + 0xA0 + (params[2] << 4));
    return 0;
}

s32 SetUserVector(void* amx, s32* params) {
    Vec4* in;
    Vec4* dst = (Vec4*)((u8*)params[1] + 0xA0 + (params[2] << 4));
    func_001042D8(amx, params[3], &in);
    *dst = *in;
    return 0;
}

s32 GetHash(void* amx, s32* params) {
    return *(s32*)((u8*)params[1] + 0x64);
}

s32 GetNamedObject(void* amx, s32* params) {
    return func_00171180(params[1]);
}

s32 SendMessage(void* amx, s32* params) {
    s32 ret;
    s32 msgIdx = ((s32*)((u8*)params[2] + 0x80))[params[3]];
    if (msgIdx >= 0) {
        func_002011F0(*(u8**)((u8*)params[2] + 8) + 8, &ret, msgIdx, 2, params[2], params[1]);
        ret = 1;
    } else {
        ret = 0;
    }
    return 0;
}

s32 IsButtonPressed(void* amx, s32* params) {
    return D_65DC00[params[1]].held & params[2];
}

s32 IsButtonPressedOnce(void* amx, s32* params) {
    return D_65DC00[params[1]].pressed & params[2];
}
