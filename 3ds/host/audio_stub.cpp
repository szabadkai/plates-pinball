// Host test build: no sound.
#include "audio.h"
bool Audio::open(const std::string &) { return false; }
void Audio::close() {}
void Audio::sfx(const std::string &) {}
void Audio::voice(const std::string &, int) {}
double Audio::voiceLength(const std::string &) const { return 0; }
void Audio::music(const std::string &) {}
void Audio::pause(bool) {}
void Audio::mix(int16_t *, int) {}
