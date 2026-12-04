#pragma once

// Registers the `.br` client command and its subcommands:
//   .br info      — mod + graphics environment info
//   .br fps       — current / smoothed / peak FPS
//   .br profiler  — full frame-time statistics
//   .br reload    — reload configuration from disk
//   .br debug     — toggle the debug overlay (chat mode in v0.1)
//
// Registered once per enable; the command handler only reads thread-safe
// snapshots from Runtime, so it is safe to run on the command/chat thread.

namespace bedrock_renderer::mod {

void registerCommands();

} // namespace bedrock_renderer::mod
