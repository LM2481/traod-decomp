extern const char D_00410FD0[]; /* "./shell/physics/sysMemory.cpp" */
extern const char D_00417ED0[]; /* "ptr != NULL" */

extern "C" {
void __assert(const char* file, int line, const char* expr);

void* sysMemory_CheckPtr1(void* self, void* ptr) {
    (void)self;
    if (ptr == 0) {
        __assert(D_00410FD0, 0x1A, D_00417ED0);
    }
    return ptr;
}

void* sysMemory_CheckPtr2(void* self, void* ptr) {
    (void)self;
    if (ptr == 0) {
        __assert(D_00410FD0, 0x20, D_00417ED0);
    }
    return ptr;
}
}
