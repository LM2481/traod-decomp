extern const char D_00410FD0[]; /* "./shell/physics/sysMemory.cpp" */
extern const char D_00417ED0[]; /* "ptr != NULL" */

extern "C" {
void func_00225580(const char* file, int line, const char* expr);

void* func_002006B0(void* self, void* ptr) {
    (void)self;
    if (ptr == 0) {
        func_00225580(D_00410FD0, 0x1A, D_00417ED0);
    }
    return ptr;
}

void* func_002006F0(void* self, void* ptr) {
    (void)self;
    if (ptr == 0) {
        func_00225580(D_00410FD0, 0x20, D_00417ED0);
    }
    return ptr;
}
}
