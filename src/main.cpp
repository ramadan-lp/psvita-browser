#include "browser_ui.hpp"
#include <psp2/kernel/processmgr.h>

int main(int /*argc*/, char* /*argv*/[]) {
    BrowserUI app;
    if (app.init()) {
        app.run();
    }
    sceKernelExitProcess(0);
    return 0;
}
