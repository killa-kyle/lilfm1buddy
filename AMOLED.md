# FM1Buddy on the round Waveshare ESP32-S3 Touch AMOLED 1.75-B

This experimental target builds on LilFM1Buddy. It has a 466 × 466 CO5300 screen, CST9217 touch,
ES8311 DAC and a speaker amp. The synth plays through the board. See the
[Waveshare BSP](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75/tree/main/firmware/brookesia/components/waveshare__esp32_s3_touch_amoled_1_75)
for the pinout, LCD setup and audio clocks, and Waveshare's bundled SensorLib for the touch packet layout.

## Play

Choose SYNTH. The top arrows select a track and engine. Minus and plus change the track's preset.
Tap notes to audition. USB MIDI Note On and Off from a connected controller play the selected track.
The first three tracks each have six voices and three original patches.

| Track | Engine | Patches |
| --- | --- | --- |
| 1 | Two-operator FM | Glass, Wire, Chime |
| 2 | Additive organ | Reed, Pipe, Gospel |
| 3 | Filtered oscillator | Saw, Pulse, Triangle |
| 4 | [Felucca](https://github.com/hugelton/Felucca-Engines) | 37 patches across Analog, LoFi, Trio, Wheel, Noise and Phase |
| 5 | [DUBWISE 0.4.2](https://github.com/DocRuzzy/dubwise-fm) | Bass, Lead, Drum Kit (kick, snare and hat repeat every three keys) |
| 6 | [CHOPPAH SDK](https://github.com/profikid/choppah-sdk) | Five synthesized test breaks, 16 slices each starting at MIDI 60 |

Tracks 4–6 run native DSP at 44.1 kHz on the ESP32. They expose selected voices and controls.
Felucca uses a separate envelope and up to three voices. CHOPPAH uses SDK-generated audio.
Full firmware interfaces, effect chains, sampled break libraries and SHRUB DSP are outside this build.

REC starts recording or switches between overdub and playback. Each track holds one note per
sixteenth step. Record a line, change tracks and layer a second line as the first repeats.
The loop is four bars of 4/4 at 120 BPM. PLAY starts the saved phrase. STOP stops playback.
CLEAR asks for confirmation before clearing just the selected lane. After leaving record mode,
allow two seconds for the current track, six patch selections and one phrase to save to NVS.
There is no arrangement editor, audio recording or import of other instruments' preset files.

## Link both screens

Power both devices independently. Eject the USB drive on the computer, disconnect, connect
directly to a powered FM-1 via a USB data cable and power up the board. Save FM-1 edits first.
With playback stopped, select FM-1, RAM LINK and CONTINUE. This temporarily interrupts the
running firmware and uses its USB boot command to start stage.app in RAM. It requires firmware
that accepts the command. Return to SYNTH. The display should say FM-1 LINK.

SELECT changes engine, Knob 1 or PRESETS changes sound, OCT changes octave and PLAY and REC
control the loop. The FM-1 keyboard sends held keys. Both screens follow the ESP32.
This mode has a dedicated control layout. The FM-1 runs the controller while the ESP32 renders audio. Restart an older RAM session and reload the matching stage.app to sync the new tracks.
Restart the FM-1 to return to its installed firmware. No firmware install is needed for engine changes.

## Physical firmware

With normal firmware running, FM-1 offers preset commands for Felucca and SHRUB as described in
the RLCD section. FIRMWARE opens the separate RAM picker. Back up settings first. The actual
selection and confirmation are on the FM-1. Confirming an install replaces firmware and can
replace settings. Keep power connected. Use backups only on their original FM-1.

## Build

Use the pinned submodules. From the root run `sh tools/engines.sh` with Git, Python 3 and a C compiler
to fetch pinned sources and generate tables in deps/. Run `sh tests/engines.sh` on Linux with
ASan and UBSan available, then `pio run -e amoled`. This target has a different partition layout
from RLCD. Make a verified backup before installing. Build the RAM companion with
`PI32V2_TOOLCHAIN=/path/to/pi32v2 sh picker/stage.sh` using pi32v2 LLVM 23.1.5-2.
Copy `build/stage.app` and the standard `lilfm1.bin` to the LILBUDDY drive root.
Keep private snapshots local. Eject the drive to access serial commands `stage`, `info` and `ls`.
Run `g++ -std=c++17 tests/synth.cpp -o /tmp/test-synth && /tmp/test-synth` to test the DSP.

With the board ejected and still attached, `stage` reports the last touch position in display
pixels, the current bank (128 × zero-based track + patch), transport (0 stopped, 1 playing, 2 recording), and the peak
sample value. A nonzero peak confirms generated samples only. `audition` plays C, E and G
when stopped. For a different touch orientation, `axes N` saves a bitmask from 0 to 7.
Bit 4 swaps the axes first, then bits 1 and 2 mirror X and Y respectively. The default is 3,
following the [Waveshare audio example](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75/blob/main/examples/arduino/08_ES8311/08_ES8311.ino).

With playback stopped and keys released, the serial command `engines` silently checks each
new patch and times 512 blocks with one note on each new track using their first patches.
The diagnostic restores patch selections. Timing covers the native render function only.
