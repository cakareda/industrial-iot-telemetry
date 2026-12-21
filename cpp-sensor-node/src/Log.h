#pragma once

#include <iostream>
#include <mutex>
#include <sstream>

// Thread-safe logging: every call writes one complete line.
//
// With plain `std::cerr << a << b` from several threads, the pieces of
// different lines can interleave ("connection lostconnection lost").
// Here the line is first built in a string, then written while holding a
// mutex, so lines never mix.
inline std::mutex& logMutex() {
    static std::mutex mutex;  // one mutex shared by the whole program
    return mutex;
}

// Usage: logLine(std::cerr, "Sensor ", id, ": read failed");
template <typename... Args>
void logLine(std::ostream& out, const Args&... args) {
    std::ostringstream line;
    (line << ... << args);  // C++17 "fold expression": line << arg1 << arg2 << ...
    std::lock_guard<std::mutex> lock(logMutex());  // unlocked automatically (RAII)
    out << line.str() << std::endl;
}
