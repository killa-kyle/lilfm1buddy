#pragma once
#include <cstring>
#define LOW 0
static unsigned now;
static int level = 1;
unsigned millis() { return now; }
int digitalRead(int) { return level; }
