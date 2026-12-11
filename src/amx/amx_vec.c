#include "sdk/eetypes.h"

typedef struct Vec4 {
    f32 x, y, z, w;
} Vec4;

typedef struct AmxVecEntry {
    Vec4* ptr;
    s32 restore;
} AmxVecEntry;

extern s32 D_004183A4;
extern Vec4* D_00414B98;
extern AmxVecEntry D_456DA0[];

s32 func_002028C0(void* amx, s32 param, Vec4** out);

void func_00104178(Vec4** p) {
    s32 idx = D_004183A4;
    Vec4* slot;

    D_456DA0[idx].ptr = *p;
    D_456DA0[idx].restore = 0;
    slot = &D_00414B98[idx];
    *slot = **p;
    D_004183A4 = idx + 1;
    *p = slot;
}

void func_001041F0(Vec4** p) {
    s32 idx = D_004183A4;
    Vec4* slot;

    D_456DA0[idx].ptr = *p;
    D_456DA0[idx].restore = 1;
    slot = &D_00414B98[idx];
    *slot = **p;
    D_004183A4 = idx + 1;
    *p = slot;
}

void func_00104268(void) {
    s32 i;
    s32 count = D_004183A4;

    for (i = 0; i < count; i++) {
        if (D_456DA0[i].restore != 0) {
            *D_456DA0[i].ptr = D_00414B98[i];
        }
    }
    D_004183A4 = 0;
}

s32 func_001042D8(void* amx, s32 param, Vec4** out) {
    s32 ret = func_002028C0(amx, param, out);
    if (((u32)(*out) & 0xF) != 0) {
        func_00104178(out);
    }
    return ret;
}

s32 func_00104328(void* amx, s32 param, Vec4** out) {
    s32 ret = func_002028C0(amx, param, out);
    if (((u32)(*out) & 0xF) != 0) {
        func_001041F0(out);
    }
    return ret;
}
