// Host test with synthetic audio, no microphone, game, permission prompt or socket.
#include "rt.h"
#include <assert.h>
#include <stdatomic.h>
#undef LD32
#define LD32(addr) 0u  // No hunter loaded.
#include "voice.c"

uintptr_t g_guest_base;
static IpadMicAccess access_result;
static int requests;
static atomic_bool away, joined, pressed;
static atomic_int mode, sent;

IpadMicAccess ipad_mic_access(void) { requests++; return access_result; }
bool ui_window_away(void) { return away; }
bool ldn_net_up(void) { return joined; }
uint32_t ldn_own_ip(void) { return 0xa9fe0102; }
bool host_talk_held(void) { return pressed; }
int config_voice_mode(void) { return mode; }
bool config_noise_suppression(void) { return true; }
float config_mic_gain(void) { return 1; }
float config_voice_gain(void) { return 1; }
void rt_log(const char *fmt, ...) { (void)fmt; }

void ldn_send_aux(const void *data, uint32_t len) {
    Header h;
    assert(len > sizeof h);
    memcpy(&h, data, sizeof h);
    assert(h.magic == 0xe7 && h.id == ldn_own_ip());
    assert(opus_packet_get_nb_samples((const uint8_t *)data + sizeof h, len - sizeof h, 48000) == 480);
    sent++;
}

int main(void) {
    assert(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
    assert(SDL_Init(SDL_INIT_AUDIO));
    assert(!strcmp(SDL_GetCurrentAudioDriver(), "dummy"));
    assert(voice_selftest() > 0);  // synthetic tone through Opus with packet loss
    joined = true;
    voice_tick();
    joined = false;
    mode = 2;
    voice_tick();
    assert(!requests && !g_mic);  // off in a room, or enabled outside a room

    access_result = IPAD_MIC_WAIT;
    voice_test(true);
    assert(voice_test_on() && !g_mic && requests == 1);
    voice_test(false);
    access_result = IPAD_MIC_ALLOWED;
    voice_tick();
    assert(!voice_test_on() && !g_mic && requests == 1);

    access_result = IPAD_MIC_WAIT;
    voice_test(true);
    access_result = IPAD_MIC_DENIED;
    voice_tick();
    assert(!g_mic && !voice_test_on() && strstr(voice_error(), "Settings"));
    voice_tick();
    access_result = IPAD_MIC_ALLOWED;
    voice_test(true);
    assert(g_mic && g_out && voice_test_on() && !*voice_error());
    joined = true;
    pressed = true;
    voice_tick();
    SDL_Delay(160);
    assert(!sent && !voice_sending());  // a local test stays local even in a room

    pressed = false;
    voice_tick();
    voice_test(false);
    SDL_Delay(100);
    assert(g_mic && !sent && !voice_sending());
    pressed = true;
    voice_tick();
    for (int n = 0; n < 100 && !sent; n++) SDL_Delay(10);
    assert(sent && voice_sending());
    away = true;
    voice_tick();
    assert(!g_mic && !g_out && !voice_sending());
    away = false;
    pressed = false;
    voice_tick();
    assert(g_mic && g_out);
    joined = false;
    voice_tick();
    assert(!g_mic && !g_out);
    voice_shutdown();
    SDL_Quit();
    puts("iPad voice permissions, Opus, local monitor, push to talk and lifecycle: OK");
}
