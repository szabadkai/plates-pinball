// Sound effects as tiny chip.js songs, so they share the soundtrack's voices
// (D minor, SID-style instruments). Rendered once in the music worker.
// gain: level after the renderer normalises every effect to full scale.
const T = 'tempo 150\ndrive 1\n';

export const SFX = {
  flip: { gain: 0.22, mml: `${T}inst k wave=n,p arp=30,0 pw=50 adsr=0,3,0,0
noise: @k v12 o3 c32 r32` },
  bumper: { gain: 0.3, mml: `${T}inst b wave=p arp=19,12,7,0,-5,-12 pw=25 adsr=0,9,0,2 ring=2.76
inst t wave=n arp=40 adsr=0,2,0,0
pulse1: @b v14 o4 d16 r16
noise: @t v10 o3 c32 r32 r16` },
  sling: { gain: 0.26, mml: `${T}inst s wave=n,p,p arp=30,0,-7 pw=12 adsr=0,5,0,0
pulse1: @s v13 o3 a32 r16` },
  drop: { gain: 0.26, mml: `${T}inst d wave=p arp=0,0,-12,-24 pw=12 adsr=0,6,0,0
pulse1: @d v13 o5 d32 r16` },
  reset: { gain: 0.2, mml: `${T}inst r wave=n arp=0,3,6,9,12,15,18 adsr=0,9,0,0
noise: @r v12 o2 c16 r16` },
  lane: { gain: 0.2, mml: `${T}inst l wave=t arp=0,7,12 adsr=0,6,4,3
tri: @l v13 o5 a16 r16` },
  letter: { gain: 0.18, mml: `${T}inst l wave=p pw=25 adsr=0,4,0,0
pulse1: @l v12 o5 a32 r32` },
  rampUp: { gain: 0.2, mml: `${T}inst u wave=p slide=-12/28 pw=15-50/2 adsr=2,24,6,4
pulse1: @u v12 o4 d4 r8` },
  ramp: { gain: 0.3, mml: `${T}inst a wave=p pw=25 adsr=0,6,5,3
pulse1: @a v13 l32 o5 d f a > d r8` },
  stone: { gain: 0.3, mml: `${T}inst s wave=t ring=2.76 adsr=0,22,0,8
tri: @s v14 o6 d16 a16 r8` },
  scoop: { gain: 0.42, mml: `${T}inst s wave=t slide=12/18 adsr=0,24,0,4
inst n wave=n arp=12,0,-12 adsr=0,10,0,0
tri: @s v15 o3 d8 r8
noise: @n v9 o2 c16 r8.` },
  eject: { gain: 0.3, mml: `${T}inst e wave=n,p arp=19,0,-12 pw=50 adsr=0,8,0,0
pulse1: @e v13 o3 d32 r16` },
  launch: { gain: 0.3, mml: `${T}inst w wave=n adsr=1,22,0,6 filter=bp cut=400>5000/22 res=0.6
noise: @w v14 o4 c8 r8` },
  nephite: { gain: 0.36, mml: `${T}inst n wave=t arp=0,0,12,12|0,0,12,12 vib=0.2 adsr=0,30,6,10
inst e wave=p pw=12 arp=0,7,12|0,7,12 adsr=0,20,4,8
tri: @n v14 l16 o5 d f a > d4 r4
pulse1: @e v7 l16 o5 r32 d f a > d4 r8.` },
  multiball: { gain: 0.42, mml: `${T}inst l wave=s,p pw=25 vib=0.25 adsr=0,14,10,6 filter=lp cut=1200-3000/20 res=0.4
inst c wave=p arp=0,3,7|0,3,7 pw=12-45/2 adsr=0,12,8,4
inst k wave=n,p arp=36,19,12,7,3,0,-3,-5 pw=50 adsr=0,8,0,0
pulse1: @l v14 l16 o4 d f a > d8 < a > d f2 r4
pulse2: @c v9 l8 o4 d d c c d4. r4
noise: @k v13 o2 l8 c r c r c4 r4` },
  jackpot: { gain: 0.4, mml: `${T}inst c wave=p arp=0,4,7,12|0,4,7,12 pw=25 adsr=0,10,9,4
inst k wave=n,p arp=36,19,12,7,3,0,-3,-5 pw=50 adsr=0,8,0,0
pulse1: @c v14 l16 o5 d d a a > d4 r8
noise: @k v13 o2 l8 c c c4 r8` },
  crossing: { gain: 0.42, mml: `${T}inst l wave=s pw=25 vib=0.3 slide=-3/6 adsr=1,20,11,8 filter=lp cut=800-2600/16 res=0.5
inst s wave=n adsr=8,40,4,20 filter=bp cut=300-1400/9 res=0.7
pulse1: @l v14 l8 o4 d f a > d f a4 g4 a2 r4
noise: @s v8 l2 c c c r4` },
  save: { gain: 0.3, mml: `${T}inst s wave=t adsr=0,8,6,4
tri: @s v14 l16 o5 a f a > d8 r8` },
  drain: { gain: 0.32, mml: `${T}inst d wave=s vib=0.4 adsr=0,30,8,12 filter=lp cut=2000>200/60 res=0.5
pulse1: @d v14 l8 o4 a f d < a2 r4` },
  start: { gain: 0.36, mml: `${T}inst l wave=p pw=20-50/1.2 vib=0.2 adsr=1,14,10,6
inst b wave=t adsr=0,10,10,4
pulse1: @l v14 l8 o4 d f a > d4 r8
tri: @b v14 l4 o3 d d r8` },
  over: { gain: 0.36, mml: `${T}inst l wave=p pw=20-50/1.2 vib=0.3 adsr=1,20,9,12
pulse1: @l v14 l8 o4 a f d < a2 r4` },
};
