// ndsp behind the SDL audio calls in shim3ds/SDL.h: one stereo 16-bit channel fed by a
// thread that refills finished wave buffers from the mixer callback.
#include <3ds.h>
#include <cstring>
#include "SDL.h"

namespace {
const int NBUF = 4, FRAMES = 512;
ndspWaveBuf wbuf[NBUF];
int16_t *mem = nullptr;
LightLock lock;
LightEvent wake;
Thread thread = nullptr;
volatile bool running = false, paused = true;
SDL_AudioCallback cb = nullptr;
void *ud = nullptr;
const char *err = "";

void onFrame(void *) { LightEvent_Signal(&wake); }

void fill(ndspWaveBuf &b) {
  int bytes = FRAMES * 4;
  LightLock_Lock(&lock);
  if (paused || !cb) memset((void *)b.data_pcm16, 0, bytes);
  else cb(ud, (Uint8 *)b.data_pcm16, bytes);
  LightLock_Unlock(&lock);
  DSP_FlushDataCache(b.data_pcm16, bytes);
  ndspChnWaveBufAdd(0, &b);
}

void loop(void *) {
  while (running) {
    for (auto &b : wbuf)
      if (b.status == NDSP_WBUF_DONE || b.status == NDSP_WBUF_FREE) fill(b);
    LightEvent_Wait(&wake);
  }
}
} // namespace

SDL_AudioDeviceID SDL_OpenAudioDevice(const char *, int, const SDL_AudioSpec *want, SDL_AudioSpec *have, int) {
  if (R_FAILED(ndspInit())) { err = "ndspInit failed (no sdmc:/3ds/dspfirm.cdc?)"; return 0; }
  *have = *want;
  have->channels = 2;
  have->format = AUDIO_S16SYS;
  cb = want->callback;
  ud = want->userdata;
  ndspSetOutputMode(NDSP_OUTPUT_STEREO);
  ndspChnReset(0);
  ndspChnSetInterp(0, NDSP_INTERP_LINEAR);
  ndspChnSetRate(0, (float)want->freq);
  ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);
  float mix[12] = {1, 1};
  ndspChnSetMix(0, mix);
  mem = (int16_t *)linearAlloc(NBUF * FRAMES * 4);
  memset(mem, 0, NBUF * FRAMES * 4);
  memset(wbuf, 0, sizeof wbuf);
  for (int i = 0; i < NBUF; i++) {
    wbuf[i].data_pcm16 = mem + i * FRAMES * 2;
    wbuf[i].nsamples = FRAMES;
    wbuf[i].status = NDSP_WBUF_FREE;
  }
  LightLock_Init(&lock);
  LightEvent_Init(&wake, RESET_ONESHOT);
  ndspSetCallback(onFrame, nullptr);
  running = true;
  s32 prio = 0x30;
  svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
  thread = threadCreate(loop, nullptr, 32 * 1024, prio - 1, -2, false);
  return 1;
}

void SDL_PauseAudioDevice(SDL_AudioDeviceID, int p) { paused = p != 0; }
void SDL_LockAudioDevice(SDL_AudioDeviceID) { LightLock_Lock(&lock); }
void SDL_UnlockAudioDevice(SDL_AudioDeviceID) { LightLock_Unlock(&lock); }
void SDL_CloseAudioDevice(SDL_AudioDeviceID) {
  if (!running) return;
  running = false;
  LightEvent_Signal(&wake);
  threadJoin(thread, U64_MAX);
  threadFree(thread);
  ndspChnWaveBufClear(0);
  ndspExit();
  linearFree(mem);
}
const char *SDL_GetError() { return err; }
