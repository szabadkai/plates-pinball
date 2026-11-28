// Mixer standing in for src/sfx.js, src/music.js and src/voice.js: baked 16-bit
// mono clips (brick/data/audio), music crossfades and ducks under the narrator.
#pragma once
#include <string>
#include <vector>
#include <map>
#include <cstdint>

class Audio {
public:
  bool open(const std::string &dataDir);
  void close();
  void sfx(const std::string &name);
  void voice(const std::string &id, int pri);
  double voiceLength(const std::string &id) const;
  void music(const std::string &name); // call every frame; crossfades on change
  void pause(bool p);

  struct Clip { std::vector<int16_t> s; float gain = 1; };
  struct Voice { const Clip *clip = nullptr; size_t pos = 0; float gain = 1; bool loop = false; float fade = 1, fadeTo = 1, fadeRate = 0; bool stopAtZero = false; };
  void mix(int16_t *out, int frames);

private:
  std::map<std::string, Clip> clips;
  unsigned dev = 0;
  std::vector<Voice> sfxVoices;
  Voice narr;
  int narrPri = 0;
  Voice tracks[2];
  std::string wanted;
  // Music bus level with a duck envelope: ramp down, hold, ramp up (in samples).
  float busLevel = 0.36f;
  long duckT = -1, duckHold = 0;
};
