#pragma once
#define _POSIX_C_SOURCE 200809L
#include <setjmp.h>
#include <signal.h>
#include <csignal>
#include <fstream>
using std::ifstream;

namespace VM_POCO
{
    void setup();
    extern volatile sig_atomic_t g_signalReceived;
}
