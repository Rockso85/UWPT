#pragma once

namespace pt::xbox {

// Runs the game on the UI thread, with the console's CoreWindow already active.
// `core_window` is an ABI::Windows::UI::Core::ICoreWindow*, `log_path` a UTF-8 file the
// engine already writes to. Returns the game's exit code.
int Run(void* core_window, const char* log_path);

}  // namespace pt::xbox
