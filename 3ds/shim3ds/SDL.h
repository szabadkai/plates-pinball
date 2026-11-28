// The slice of SDL's audio API that brick/src/audio.cpp uses, played through ndsp
// (source3ds/sdl_audio.cpp), so the Brick mixer builds unchanged on the 3DS.
#pragma once
#include <cstdint>
typedef uint8_t Uint8;
typedef uint16_t Uint16;
typedef uint32_t SDL_AudioDeviceID;
typedef void (*SDL_AudioCallback)(void *userdata, Uint8 *stream, int len);
#define AUDIO_S16SYS 0x8010
struct SDL_AudioSpec { int freq; Uint16 format; Uint8 channels; Uint16 samples; SDL_AudioCallback callback; void *userdata; };
SDL_AudioDeviceID SDL_OpenAudioDevice(const char *device, int iscapture, const SDL_AudioSpec *want, SDL_AudioSpec *have, int allowed);
void SDL_PauseAudioDevice(SDL_AudioDeviceID dev, int pause);
void SDL_LockAudioDevice(SDL_AudioDeviceID dev);
void SDL_UnlockAudioDevice(SDL_AudioDeviceID dev);
void SDL_CloseAudioDevice(SDL_AudioDeviceID dev);
const char *SDL_GetError();
