/* PRIVATE: between the files in android/ */
#ifndef OSK_NATIVE_H
#define OSK_NATIVE_H
#include <android/native_window.h>
ANativeWindow *osk_android_window(unsigned *gen);
int osk_android_window_ok(unsigned gen);
void osk_android_audio_pause(int on);
void osk_android_button(unsigned mask, int down);
void osk_android_axes(float lx, float ly, float rx, float ry);
#endif
