#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
int native_begin(void);
int native_count(int t);
const char* native_name(int t, int p);
const char* native_patch(int t, int p);
void native_select(int t, int p);
void native_note(int t, int key, int velocity);
void native_clear(int t);
void native_render(int32_t* mix);
int fel_count(void);
const char* fel_name(int p);
const char* fel_patch(int p);
void fel_select(int p);
void fel_note(int key, int vel);
void fel_render(int32_t* mix);
#ifdef __cplusplus
}
#endif
