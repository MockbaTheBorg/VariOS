# Model-* controller map

Taken from the parameter tables (2026-12-01). "NRPN n": select with CC 99 = 0, CC 98 = n, set with CC 6.
Switches and choices split 0-127 into equal zones.

## Mod-CZ, D, W

| Id | Parameter |
|---|---|
| CC 1 | depth |
| CC 5 | glide |
| CC 7 | volume |
| CC 15 | tune |
| CC 17 | vell |
| CC 18 | velf |
| CC 19 | spread |
| CC 20 | contour |
| CC 21 | w1 |
| CC 22 | r1 |
| CC 23 | l1 |
| CC 24 | w2 |
| CC 25 | r2 |
| CC 26 | t2 |
| CC 27 | w3 |
| CC 28 | r3 |
| CC 29 | t3 |
| CC 30 | l2 |
| CC 31 | l3 |
| CC 42 | noise |
| CC 43 | ntype |
| CC 44 | o3kbd |
| CC 45 | fmode |
| CC 46 | kbdtr |
| CC 47 | fmod |
| CC 48 | fa |
| CC 49 | fd |
| CC 50 | fs |
| CC 51 | fdsw |
| CC 52 | ldsw |
| CC 53 | mix |
| CC 54 | oscmod |
| CC 55 | modl |
| CC 56 | modr |
| CC 57 | split |
| CC 58 | shape |
| CC 59 | scont |
| CC 60 | board |
| CC 70 | ls |
| CC 71 | emph |
| CC 73 | la |
| CC 74 | cutoff |
| CC 75 | ld |
| CC 76 | lfor |
| CC 79 | lfow |
| CC 91 | reverb |
| CC 105 | env a attack |
| CC 106 | env a decay |
| CC 107 | env a sustain |
| CC 108 | env b attack |
| CC 109 | env b decay |
| CC 110 | env b sustain |
| CC 111 | env c attack |
| CC 112 | env c decay |
| CC 113 | env c sustain |
| CC 114 | vmode |
| CC 115 | uni |
| CC 116 | udet |
| NRPN 0 | slot 1 source |
| NRPN 1 | slot 1 destination |
| NRPN 2 | slot 1 amount |
| NRPN 3 | slot 2 source |
| NRPN 4 | slot 2 destination |
| NRPN 5 | slot 2 amount |
| NRPN 6 | slot 3 source |
| NRPN 7 | slot 3 destination |
| NRPN 8 | slot 3 amount |
| NRPN 9 | slot 4 source |
| NRPN 10 | slot 4 destination |
| NRPN 11 | slot 4 amount |
| NRPN 12 | slot 5 source |
| NRPN 13 | slot 5 destination |
| NRPN 14 | slot 5 amount |
| NRPN 15 | slot 6 source |
| NRPN 16 | slot 6 destination |
| NRPN 17 | slot 6 amount |

## Mod-ARP

| Id | Parameter |
|---|---|
| CC 5 | port |
| CC 7 | volume |
| CC 14 | trans |
| CC 17 | vela |
| CC 18 | velf |
| CC 20 | c1 |
| CC 21 | f1 |
| CC 22 | pw1 |
| CC 23 | fm1a1 |
| CC 24 | fm1a2 |
| CC 25 | pwm1 |
| CC 26 | fm1s1 |
| CC 27 | fm1s2 |
| CC 28 | pwm1s |
| CC 29 | lf1 |
| CC 30 | c2 |
| CC 31 | f2 |
| CC 42 | pw2 |
| CC 43 | fm2a1 |
| CC 44 | fm2a2 |
| CC 45 | pwm2 |
| CC 46 | fm2s1 |
| CC 47 | fm2s2 |
| CC 48 | pwm2s |
| CC 49 | sync |
| CC 50 | mxa |
| CC 51 | mx1 |
| CC 52 | mx2 |
| CC 53 | mxas |
| CC 54 | mx1s |
| CC 55 | mx2s |
| CC 56 | sh1 |
| CC 57 | sh2 |
| CC 58 | lag |
| CC 59 | sh1s |
| CC 60 | sh2s |
| CC 61 | shtrig |
| CC 62 | rev |
| CC 63 | vf1 |
| CC 66 | vf2 |
| CC 67 | vf3 |
| CC 68 | vf1s |
| CC 69 | vf2s |
| CC 70 | s |
| CC 71 | res |
| CC 72 | r |
| CC 73 | a |
| CC 74 | cut |
| CC 75 | d |
| CC 76 | lfo |
| CC 77 | vib |
| CC 80 | vf3s |
| CC 81 | hpf |
| CC 82 | gain |
| CC 83 | vcas |
| CC 84 | ara |
| CC 85 | arr |
| CC 86 | artrig |
| CC 87 | adtrig |
| CC 88 | gate |
| CC 89 | ntype |
| CC 91 | reverb |
| CC 114 | vmode |
| CC 105 | env a attack |
| CC 106 | env a decay |
| CC 107 | env a sustain |
| CC 108 | env b attack |
| CC 109 | env b decay |
| CC 110 | env b sustain |
| CC 111 | env c attack |
| CC 112 | env c decay |
| CC 113 | env c sustain |
| NRPN 0 | slot 1 source |
| NRPN 1 | slot 1 destination |
| NRPN 2 | slot 1 amount |
| NRPN 3 | slot 2 source |
| NRPN 4 | slot 2 destination |
| NRPN 5 | slot 2 amount |
| NRPN 6 | slot 3 source |
| NRPN 7 | slot 3 destination |
| NRPN 8 | slot 3 amount |
| NRPN 9 | slot 4 source |
| NRPN 10 | slot 4 destination |
| NRPN 11 | slot 4 amount |
| NRPN 12 | slot 5 source |
| NRPN 13 | slot 5 destination |
| NRPN 14 | slot 5 amount |
| NRPN 15 | slot 6 source |
| NRPN 16 | slot 6 destination |
| NRPN 17 | slot 6 amount |

## Mod-Phys

| Id | Parameter |
|---|---|
| CC 5 | glide |
| CC 7 | volume |
| CC 14 | transpose |
| CC 15 | tune |
| CC 16 | bend |
| CC 17 | velsens |
| CC 19 | spread |
| CC 20 | exciter |
| CC 21 | position |
| CC 22 | hardness |
| CC 23 | force |
| CC 24 | noise |
| CC 25 | stiff |
| CC 26 | detune |
| CC 27 | struct |
| CC 28 | modes |
| CC 29 | body |
| CC 30 | bodymix |
| CC 31 | bodysize |
| CC 42 | voices |
| CC 43 | pipe |
| CC 44 | stop16 |
| CC 45 | stop8 |
| CC 46 | stop4 |
| CC 47 | stop223 |
| CC 48 | stop2 |
| CC 49 | mixture |
| CC 50 | sag |
| CC 72 | release |
| CC 73 | attack |
| CC 74 | bright |
| CC 75 | decay |
| CC 76 | vibrate |
| CC 77 | vibdepth |
| CC 78 | vibdelay |
| CC 114 | mode |
| CC 105 | env a attack |
| CC 106 | env a decay |
| CC 107 | env a sustain |
| CC 108 | env b attack |
| CC 109 | env b decay |
| CC 110 | env b sustain |
| CC 111 | env c attack |
| CC 112 | env c decay |
| CC 113 | env c sustain |
| NRPN 0 | slot 1 source |
| NRPN 1 | slot 1 destination |
| NRPN 2 | slot 1 amount |
| NRPN 3 | slot 2 source |
| NRPN 4 | slot 2 destination |
| NRPN 5 | slot 2 amount |
| NRPN 6 | slot 3 source |
| NRPN 7 | slot 3 destination |
| NRPN 8 | slot 3 amount |
| NRPN 9 | slot 4 source |
| NRPN 10 | slot 4 destination |
| NRPN 11 | slot 4 amount |
| NRPN 12 | slot 5 source |
| NRPN 13 | slot 5 destination |
| NRPN 14 | slot 5 amount |
| NRPN 15 | slot 6 source |
| NRPN 16 | slot 6 destination |
| NRPN 17 | slot 6 amount |
| NRPN 18 | matrix LFO rate |
| NRPN 19 | matrix LFO wave |

## Mod-SF2

| Id | Parameter |
|---|---|
| CC 7 | volume |
| CC 14 | transpose |
| CC 15 | tune |
| CC 16 | bend |
| CC 18 | velfc |
| CC 20 | wheel |
| CC 71 | reso |
| CC 72 | release |
| CC 73 | attack |
| CC 74 | cutoff |
| CC 75 | decay |
| CC 76 | vibrate |
| CC 77 | vibdepth |
| CC 91 | reverb |
| CC 105 | env a attack |
| CC 106 | env a decay |
| CC 107 | env a sustain |
| CC 108 | env b attack |
| CC 109 | env b decay |
| CC 110 | env b sustain |
| CC 111 | env c attack |
| CC 112 | env c decay |
| CC 113 | env c sustain |
| NRPN 0 | slot 1 source |
| NRPN 1 | slot 1 destination |
| NRPN 2 | slot 1 amount |
| NRPN 3 | slot 2 source |
| NRPN 4 | slot 2 destination |
| NRPN 5 | slot 2 amount |
| NRPN 6 | slot 3 source |
| NRPN 7 | slot 3 destination |
| NRPN 8 | slot 3 amount |
| NRPN 9 | slot 4 source |
| NRPN 10 | slot 4 destination |
| NRPN 11 | slot 4 amount |
| NRPN 12 | slot 5 source |
| NRPN 13 | slot 5 destination |
| NRPN 14 | slot 5 amount |
| NRPN 15 | slot 6 source |
| NRPN 16 | slot 6 destination |
| NRPN 17 | slot 6 amount |
| NRPN 18 | matrix LFO rate |
| NRPN 19 | matrix LFO wave |

## Mod-JV80

| Id | Parameter |
|---|---|
| CC 14 | transpose |
| CC 15 | tune |
| CC 20 | volume |
| CC 71 | reso |
| CC 72 | release |
| CC 73 | attack |
| CC 74 | cutoff |

## Mod-XV3080

| Id | Parameter |
|---|---|
| CC 14 | transpose |
| CC 15 | tune |
| CC 20 | volume |
| CC 71 | reso |
| CC 72 | release |
| CC 73 | attack |
| CC 74 | cutoff |

Patches: CC 0 picks the bank (`INT Internal` = 0, then the card files by name; 100-109 the user banks), CC 32 the
group of 128 (0 for patches 1-128, 1 for 129-256 and so on), then Program Change.

## Mod-DX7

| Id | Parameter |
|---|---|
| CC 5 | porta_time |
| CC 14 | transpose |
| CC 15 | tune |
| CC 16 | bend |
| CC 20 | volume |
| CC 21 | alg |
| CC 22 | feedback |
| CC 23 | lfo_amd |
| CC 24 | pms |
| CC 25 | lfo_sync |
| CC 26 | osc_sync |
| CC 27 | op |
| CC 28 | op_on |
| CC 29 | ol |
| CC 30 | mode |
| CC 31 | coarse |
| CC 42 | fine |
| CC 43 | detune |
| CC 44 | kvs |
| CC 45 | ams |
| CC 46 | r1 |
| CC 47 | r2 |
| CC 48 | r3 |
| CC 49 | r4 |
| CC 50 | l1 |
| CC 51 | l2 |
| CC 52 | l3 |
| CC 53 | l4 |
| CC 54 | pr1 |
| CC 55 | pr2 |
| CC 56 | pr3 |
| CC 57 | pr4 |
| CC 58 | pl1 |
| CC 59 | pl2 |
| CC 60 | pl3 |
| CC 61 | pl4 |
| CC 62 | bp |
| CC 63 | ld |
| CC 65 | porta |
| CC 66 | rd |
| CC 67 | lc |
| CC 68 | rc |
| CC 69 | rs |
| CC 76 | lfo_speed |
| CC 77 | lfo_pmd |
| CC 78 | lfo_delay |
| CC 79 | lfo_wave |
| CC 80 | step |
| CC 81 | gliss |
| CC 82 | wheel_range |
| CC 83 | wheel_assign |
| CC 84 | at_range |
| CC 85 | at_assign |
| CC 86 | breath_range |
| CC 87 | breath_assign |
| CC 88 | foot_range |
| CC 89 | foot_assign |
| CC 90 | engine |
| CC 91 | reverb |
| CC 114 | mono |
| NRPN 32 | playmode |
| NRPN 33 | edit |
| NRPN 34 | split |
| NRPN 35 | b_channel |
| NRPN 36 | a_level |
| NRPN 37 | a_pan |
| NRPN 38 | a_octave |
| NRPN 39 | b_level |
| NRPN 40 | b_pan |
| NRPN 41 | b_octave |
| NRPN 42 | b_detune |

## All synths

Program change and CC 0 (`SDK/api/patch.h`): every synth with our patches takes CC 0 = 100..109 for the user banks
User0..User9 (the bank opens first, its file is read; the program then picks its slot). Mod-CZ, D, W, O, P: CC 0 = 0
is the Factory bank. The synths with sources (Mod-SF2, J, Y, M1, TRex, WS, Nord, Virus) keep CC 0 / 32 below 100 for them; their
sources are their factory sounds.

CC 1 mod wheel, 11 expression, channel pressure, 64 sustain, 120 / 121 / 123. CC 7 is the Volume parameter, except in J
(channel volume) and Y (part volume), where the Volume parameter is CC 20.

Effects (every synth, since 2026-12-03): no CC numbers. Reverb, chorus and multi-effect are NRPN MSB 1, 2 and 3
(CC 99 = 1-3, CC 98 = LSB, CC 6 = value). Reverb: LSB 0 type, 1 send, 2 level, 16-39 the type's parameters. Chorus:
0 type, 1 send, 2 level, 3 to reverb, 16-25 parameters. Multi-effect: 0 type, 1 level, 2 to reverb, 3 to chorus,
4-6 which parameter C1-C3 change, 16-47 parameters. A parameter takes its own values (0 up to the type's maximum).
Receive aliases: CC 91 reverb send, CC 93 chorus send, CC 36 / 37 / 39 C1 / C2 / C3 (0-127 over the parameter's
range).

Matrix (X, D, W, O, P, S): sources Off, EnvA, EnvB, EnvC, FEnv, LEnv, LFO, Vel, Wheel, After, Expr, Key. A choice is
sent as a value 0-127 split into equal zones.
