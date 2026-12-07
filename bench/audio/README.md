# Audio test app (title OSKH00001)

Build: `cmake --preset vita && cmake --build --preset vita` → `build/vita/bench/audio/osk_audio_test.vpk`.

Needs `sounds.osk`, `music.osk`, `voices.osk` (from `osk-audio`) in `ux0:data/opensk/`. It draws nothing:
it plays music, ambience, an orbiting fire, a voice line, UI clicks, a crossfade and a 32-voice stress
(about 25 s), then exits. Log: `ux0:data/opensk/audio_bench_log.txt` (mix time per grain, underruns,
device errors, a hardware-MP3 setup probe).

Vita3K: unzip the VPK into `ux0/app/OSKH00001`, run `Vita3K --frontend sdl -r OSKH00001`, kill it after
`done` is logged. `results/vita3k_EMULATOR.log` is one such run: **EMULATOR, correctness only**.

On real hardware, please check: audible output, `underruns 0`, `[stress] mix avg/peak`, the
`[audiodec probe]` codes, and sleep/resume during the music phase.

Host: `build/host/tests/audio_render <pak dir> out.wav` renders the same kind of scene to a WAV;
`build/host/tests/audio_bench` times the mixer loops.
