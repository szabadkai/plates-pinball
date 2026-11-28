#include "audio.h"
#include <SDL.h>
#include <cstdio>
#include <cmath>
#include <algorithm>

static const int SR = 44100;
static const float MASTER = 0.35f, LEVEL = 0.36f, DUCKED = 0.16f;

static void callback(void *ud, Uint8 *stream, int len) {
  static_cast<Audio *>(ud)->mix((int16_t *)stream, len / 4);
}

bool Audio::open(const std::string &dir) {
  FILE *ix = fopen((dir + "/index.txt").c_str(), "r");
  if (!ix) { fprintf(stderr, "audio: no %s/index.txt\n", dir.c_str()); return false; }
  char name[64], kind[16];
  float gain;
  long n;
  while (fscanf(ix, "%63s %15s %f %ld", name, kind, &gain, &n) == 4) {
    Clip c;
    c.gain = gain;
    c.s.resize(n);
    FILE *f = fopen((dir + "/" + name + ".raw").c_str(), "rb");
    if (!f) continue;
    size_t got = fread(c.s.data(), 2, n, f);
    fclose(f);
    c.s.resize(got);
    clips[name] = std::move(c);
  }
  fclose(ix);
  SDL_AudioSpec want{}, have{};
  want.freq = SR;
  want.format = AUDIO_S16SYS;
  want.channels = 2;
  want.samples = 1024;
  want.callback = callback;
  want.userdata = this;
  dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
  if (!dev) { fprintf(stderr, "audio: %s\n", SDL_GetError()); return false; }
  if (have.freq != SR || have.channels != 2 || have.format != AUDIO_S16SYS) fprintf(stderr, "audio: got %d Hz %d ch\n", have.freq, have.channels);
  SDL_PauseAudioDevice(dev, 0);
  return true;
}

void Audio::close() {
  if (dev) SDL_CloseAudioDevice(dev);
  dev = 0;
}

void Audio::pause(bool p) { if (dev) SDL_PauseAudioDevice(dev, p ? 1 : 0); }

void Audio::sfx(const std::string &name) {
  auto it = clips.find(name);
  if (it == clips.end() || !dev) return;
  SDL_LockAudioDevice(dev);
  if (sfxVoices.size() < 24) {
    Voice v;
    v.clip = &it->second;
    v.gain = it->second.gain * 1.6f;
    sfxVoices.push_back(v);
  }
  SDL_UnlockAudioDevice(dev);
}

double Audio::voiceLength(const std::string &id) const {
  auto it = clips.find("v_" + id);
  return it == clips.end() ? 0 : it->second.s.size() / (double)SR;
}

void Audio::voice(const std::string &id, int pri) {
  auto it = clips.find("v_" + id);
  if (it == clips.end() || !dev) return;
  SDL_LockAudioDevice(dev);
  bool busy = narr.clip && narr.pos < narr.clip->s.size();
  if (!busy || narrPri < pri) {
    narr = Voice();
    narr.clip = &it->second;
    narr.gain = 1.4f;
    narrPri = pri;
    // Duck the music for the line's length.
    duckT = 0;
    duckHold = (long)it->second.s.size();
  }
  SDL_UnlockAudioDevice(dev);
}

void Audio::music(const std::string &name) {
  if (name == wanted || !dev) return;
  wanted = name;
  auto it = clips.find(name);
  SDL_LockAudioDevice(dev);
  // The current track fades out in slot 1 while the new one fades in in slot 0.
  tracks[1] = tracks[0];
  if (tracks[1].clip) { tracks[1].fadeTo = 0; tracks[1].fadeRate = 1.f / (0.8f * SR); tracks[1].stopAtZero = true; }
  tracks[0] = Voice();
  if (it != clips.end()) {
    tracks[0].clip = &it->second;
    tracks[0].loop = true;
    tracks[0].fade = 0;
    tracks[0].fadeTo = 1;
    tracks[0].fadeRate = 1.f / (0.6f * SR);
  }
  SDL_UnlockAudioDevice(dev);
}

static inline float step(float v, float to, float rate) {
  return v < to ? std::min(to, v + rate) : std::max(to, v - rate);
}

void Audio::mix(int16_t *out, int frames) {
  for (int i = 0; i < frames; i++) {
    float acc = 0;
    // Music bus with the duck envelope.
    if (duckT >= 0) {
      long ramp = (long)(0.12 * SR), back = (long)(0.5 * SR);
      if (duckT < ramp) busLevel = LEVEL + (DUCKED - LEVEL) * duckT / (float)ramp;
      else if (duckT < duckHold) busLevel = DUCKED;
      else if (duckT < duckHold + back) busLevel = DUCKED + (LEVEL - DUCKED) * (duckT - duckHold) / (float)back;
      else { busLevel = LEVEL; duckT = -2; }
      duckT++;
    }
    float m = 0;
    for (auto &t : tracks) {
      if (!t.clip || t.clip->s.empty()) continue;
      t.fade = step(t.fade, t.fadeTo, t.fadeRate);
      m += t.clip->s[t.pos] / 32768.f * t.fade;
      if (++t.pos >= t.clip->s.size()) t.pos = 0;
      if (t.stopAtZero && t.fade <= 0) t.clip = nullptr;
    }
    acc += m * busLevel;
    for (auto &v : sfxVoices)
      if (v.clip && v.pos < v.clip->s.size()) acc += v.clip->s[v.pos++] / 32768.f * v.gain;
    if (narr.clip && narr.pos < narr.clip->s.size()) acc += narr.clip->s[narr.pos++] / 32768.f * narr.gain;
    acc *= MASTER;
    int16_t s = (int16_t)std::lround(std::max(-1.f, std::min(1.f, acc)) * 32767);
    out[i * 2] = out[i * 2 + 1] = s;
  }
  sfxVoices.erase(std::remove_if(sfxVoices.begin(), sfxVoices.end(), [](const Voice &v) { return !v.clip || v.pos >= v.clip->s.size(); }), sfxVoices.end());
}
