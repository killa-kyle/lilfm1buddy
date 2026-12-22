#pragma once
#include <atomic>

#include "stage.h"
namespace stage {
extern std::atomic<int> bank, transport, beat, source;
extern std::atomic<bool> audioOK, panic;
extern std::atomic<uint32_t> touches;
void startAudio();
void persist();
void control(int);
void hit(int, int);
void ask(Command);
}  // namespace stage
