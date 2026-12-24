#pragma once

namespace cp14::platform {

// Installs listeners on the browser shell (resize, restart, resume). No-op on desktop.
void touchInstallShell();
// True when the browser shell reports a coarse-pointer (touch) device.
bool touchCoarse();

}  // namespace cp14::platform
