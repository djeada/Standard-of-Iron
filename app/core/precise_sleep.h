#pragma once

#include <chrono>

namespace App::Core {

// Sleeps to the moment asked for, within a fraction of a millisecond on every system.
//
// The standard library's sleep on Windows wakes on the system clock's 15.6 ms beat,
// which is as long as a frame: ticks arrived in pairs and a limit of 60 frames came out
// near 32. Whatever keeps time in this game sleeps here.
void sleep_until(std::chrono::steady_clock::time_point deadline);

// Tells the system that the picture waits for this thread, so it is not put on the slow
// cores and its timers are not gathered up with others to save power.
void mark_thread_as_interactive();

} // namespace App::Core
