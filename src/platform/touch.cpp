#include "platform/touch.h"

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>

EM_JS(void, cp14InstallShellListeners, (), {
    if (window.__cp14ListenersInstalled) { return; }
    window.__cp14ListenersInstalled = true;
    document.addEventListener("checkpoint14:resize", function (e) {
        var d = (e && e.detail) || {};
        try {
            if (Module && Module.ccall) {
                Module.ccall("cp14_resize", null, ["number", "number"], [d.width | 0, d.height | 0]);
            }
        } catch (error) { /* no-op */ }
    });
    document.addEventListener("checkpoint14:restart", function () {
        try {
            if (Module && Module.ccall) { Module.ccall("cp14_restart", null, [], []); }
        } catch (error) { /* no-op */ }
    });
    document.addEventListener("checkpoint14:resume", function () {
        try {
            if (Module && Module.ccall) { Module.ccall("cp14_resume", null, [], []); }
        } catch (error) { /* no-op */ }
    });
});

EM_JS(bool, cp14ShellCoarse, (), {
    return !!(window.matchMedia && window.matchMedia("(pointer: coarse)").matches);
});
#endif

namespace cp14::platform {

void touchInstallShell() {
#if defined(__EMSCRIPTEN__)
    cp14InstallShellListeners();
#endif
}

bool touchCoarse() {
#if defined(__EMSCRIPTEN__)
    return cp14ShellCoarse();
#else
    return false;
#endif
}

}  // namespace cp14::platform
