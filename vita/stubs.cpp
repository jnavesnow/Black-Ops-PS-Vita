// What the engine asks of a machine with a picture, sound and controls, answered "there is none" (first Vita test).
#include "bo1_web_prelude.h"
#include <windows.h>
#include "platform.h"
#include <string.h>
#include <dirent.h>
#include <string>
#include <psp2/net/net.h>
extern "C" {
void bo1_native_video_register(void) {}
void bo1_native_video_pump(void) {}
void bo1_native_gamepad_update(void) {}
void bo1_native_x86_install_unaligned_fixup(void) {}
void bo1_native_video_default_mode(int *w, int *h) { if (w) *w = 960; if (h) *h = 544; }
void bo1_native_video_show_pointer(int) {}
void bo1_native_video_text_input(int) {}
void bo1_native_touch_settings(int, int, float, float, float) {}
void bo1_native_touch_weapon(int, float) {}
void bo1_native_touch_layout_file(const char *) {}
int bo1_native_touch_wants_fingers(void) { return 0; }
int bo1_native_touch_is_pad(void) { return 0; }
int bo1_native_touch_shape(int, float *, float *, float *, float *, int *, int *, char *, int) { return 0; }
void bo1_native_touch_edit(int) {}
int bo1_native_touch_editing(void) { return 0; }
void bo1_native_touch_reset(void) {}
int bo1_audio_init(void) { return 0; }
void bo1_audio_shutdown(void) {}
int bo1_audio_supports(int) { return 0; }
void bo1_audio_open(int, int, int, int, int) {}
int bo1_audio_queue(int, const void *, unsigned, unsigned) { return 0; }
void bo1_audio_start(int) {}
void bo1_audio_pause(int, int) {}
void bo1_audio_params(int, float, const float *, float) {}
long long bo1_audio_progress(int, int *finished) { if (finished) *finished = 1; return 0; }
void bo1_audio_stop(int) {}
float bo1_native_cpu_percent(void) { return 0; }
int bo1_native_gpu_percent(void) { return -1; }
double bo1_native_seconds(void) { return (double)vita_now_us() / 1e6; }
int bo1_native_file_exists(const char *path) { FILE *f = fopen(path, "rb"); if (f) fclose(f); return f != nullptr; }
int bo1_native_list_dir(const char *, int, int, char *, int) { return 0; }
int bo1_native_read_line(const char *path, char *text, int size)
{
    FILE *f = fopen(path, "r"); if (!f) return 0;
    const bool ok = fgets(text, size, f) != nullptr; fclose(f); if (ok) text[strcspn(text, "\r\n")] = 0; return ok;
}
int bo1_native_write_line(const char *path, const char *text) { FILE *f = fopen(path, "w"); if (!f) return 0; fprintf(f, "%s\n", text); fclose(f); return 1; }
void bo1_native_local_address(char *text, int size) { if (size) *text = 0; }
void bo1_native_send_log(const char *) {}
void bo1_native_set_refresh_rate(int) {}
void bo1_native_restart_at_exit(const char *, const char *, const char *) {}
int bo1_native_restart_pending(void) { return 0; }
void bo1_native_restart_now(void) {}
void bo1_native_poll_commands(void) {}
int getentropy(void *p, size_t n) { static unsigned x = 0x9E3779B9u; unsigned char *b = (unsigned char *)p; while (n--) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; *b++ = (unsigned char)x; } return 0; }
}
