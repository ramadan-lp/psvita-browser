#include "browser_ui.hpp"
#include <psp2/kernel/processmgr.h>

extern "C" __attribute__((weak)) int pthread_atfork(
    void (*)(void), void (*)(void), void (*)(void)) {
    return 0;
}

int main(int /*argc*/, char* /*argv*/[]) {
    BrowserUI app;
    if (app.init()) {
        app.run();
    }
    sceKernelExitProcess(0);
    return 0;
}
