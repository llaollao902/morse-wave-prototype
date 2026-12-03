# MorseWave

Send a text message from one laptop to another **using only sound**, as Morse code beeps.
Written in **C (C11) and x86-64 NASM assembly**. One program, `morsewave`, with a menu:

* **Encoder**: text file, typed text, or live spacebar keying, to beeps (a `.wav` file, the speaker, or both).
* **Decoder**: listens through the microphone (live), or decodes a `.wav` file without playing any sound.

It replaces the earlier PixelWave image modem; some of its code (WAV, terminal, audio I/O, the assembly
ABI glue, the test channel model) is reused.

---

## 1. Honest status

| Part | Status |
|---|---|
| Assembly modules (table, strings, endian, bit operations, recursion) | **Work on Linux.** 144 checks against C references, ASan clean. Windows path only assembled, never run |
| Text to Morse to WAV (file, typed text) | **Works.** Tested. |
| WAV to text (decoder, no sound played) | **Works.** Tested. |
| Decoder with noise, echo, quiet signals, 48 kHz cards, clock error, uneven hand keying | **Works within limits** (section 9), tested **in simulation** |
| Main menu, encoder, decoder, settings screens | **Work.** Tested by driving the real program through a terminal emulator on Linux |
| Microphone and speaker through PortAudio | Code is complete. **Not verified with real laptops yet.** The first real two-laptop test is yours |
| Live spacebar keying on Windows (`GetAsyncKeyState`) | Code complete, **compiled but never run on Windows** |
| Windows build | Cross-compiled with MinGW and linked, **never executed on Windows** (no Windows machine here). That includes the Windows calling-convention path of the assembly and its ABI test, which have only been assembled, never run |

The automated tests use a *software model* of the speaker, room and microphone. They show the decoder is
correct and robust against the modelled problems. They do **not** prove that your two laptops will hear each other.
Real speakers, microphones, noise suppression and rooms differ, so expect to tune volume, distance and sensitivity
(section 7).

---

## 2. Build on Windows (MSYS2)

1. Install MSYS2 from <https://www.msys2.org>. Open **"MSYS2 MINGW64"** (not UCRT64, not MSYS).
2. Install the tools and PortAudio (one command):

       pacman -S --needed mingw-w64-x86_64-gcc mingw-w64-x86_64-nasm mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja mingw-w64-x86_64-portaudio mingw-w64-x86_64-pkgconf winpty

   Answer `Y`. If it says "failed retrieving", run the same command again.
3. Check the compiler is the 64-bit one: `gcc -dumpmachine` must print `x86_64-w64-mingw32`.
4. Build (quote the path if it has spaces):

       cd "/c/Users/YOU/Downloads/MorseWave"
       rm -rf build
       cmake -S . -B build -G Ninja
       cmake --build build
       ctest --test-dir build

   The configure step must print `MorseWave: PortAudio found -> live audio enabled`.
   If it prints a WARNING instead, PortAudio was not found and only `.wav` files will work.
5. **Run it** from the MSYS2 MINGW64 shell, in the project folder:

       ./run

   `./run` builds the program first if needed (so steps 4 can be skipped), puts the MSYS2 DLL folder on PATH
   and starts the main menu. Other forms: `./run build`, `./run test`, `./run clean`, and
   `./run encode --text "SOS" -o sos.wav` / `./run decode sos.wav` for the scripted commands.

> **The menu inside the MSYS2 window:** that window (mintty) is not a real Windows console, so a native program
> cannot read single key presses there. `./run` works around it with `winpty` (included in the install line above).
> **I could not test this on Windows.** If the menu still complains, run the program from Windows Terminal or
> PowerShell instead: add `C:\msys64\mingw64\bin` to PATH and start `build\morsewave.exe`.
> The scripted commands (`morsewave encode ...`, `morsewave decode ...`) do work in the MSYS2 window.

### Build on Linux (for development)

    sudo apt install build-essential nasm cmake ninja-build libportaudio2 portaudio19-dev
    cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build

---

## 3. Using the program

Start `./run`. The main menu:

    [1] Encoder     text -> Morse beeps
    [2] Decoder     Morse beeps -> text
    [3] Settings    speed, pitch, volume, sensitivity, audio devices
    [4] Morse chart every character with its pattern, binary and hex code
    [5] Exit

### Encoder

* **[1] Text file**: type or drag in the path of a `.txt` file.
* **[2] Type a message**: type the text and press Enter.

  Both show the Morse code and the length, warn about characters that cannot be sent, then ask where to save the
  `.wav` (Enter accepts `morse_<date>_<time>.wav` in the current folder) and whether to play it now. Playing starts
  after a 3 second countdown, so you can position the laptop.
* **[3] Live spacebar key**: **hold SPACE** and the speaker beeps for as long as you hold it. A short press is a dot,
  a long press a dash. Leave about three dots of pause between letters and a longer one between words.
  The screen shows the lengths of your last beeps and what your keying decodes to, so you can practise.
  On Windows the real key state is read, so the beep stops exactly when you release the key. On other systems
  a terminal cannot see key releases, so SPACE toggles instead (press to start, press to stop).
  Live keying only plays sound; nothing is saved.

### Decoder

* **[1] Listen (microphone)**: decodes live. The screen shows the input level, a BEEP lamp, the estimated speed,
  the letter being built and the text so far. Keys: `C` clear, `W` save the text to a file, `R` save what the
  microphone heard as a `.wav` (very useful to diagnose a failed test), `Q` back.
* **[2] Decode a WAV file**: type the path of a `.wav`. **No sound is played**: the file is read directly. The pitch
  is detected automatically. Use this when the speaker is too loud, to check a file, or to test without a microphone.

### Settings

| Setting | Meaning |
|---|---|
| Speed (WPM) | Encoder speed (5 to 40). The decoder uses it as its first guess of the sender's speed, then adapts. Set it to roughly the sender's speed for the live decoder |
| Tone pitch (Hz) | 300 to 2500, default 800. **Both laptops must use the same pitch** (the file decoder finds it by itself) |
| Volume | Encoder loudness |
| Sensitivity | Decoder 1 (strict) to 9 (hears faint beeps), default 5 |
| Speaker / Microphone | Pick a specific device, or the system default |

### Scripted use (no menu)

    morsewave encode --text "HELLO WORLD" -o hello.wav [--wpm 15] [--tone 800] [--volume 0.6]
    morsewave encode --file samples/message.txt -o message.wav
    morsewave decode hello.wav [--tone 800] [--sensitivity 5] [-o out.txt]
    morsewave devices

`samples/sample_message.wav` is a ready-made recording of `samples/message.txt`.

---

## 4. The two-laptop demonstration

Nothing is connected between the laptops except the air.

**Laptop 2 (receiver)**

1. Start `./run`. Check *Settings*: same pitch as laptop 1, and that the **Microphone** is the one you expect.
2. In Windows sound settings, for that microphone: **turn off enhancements** (noise suppression, echo cancellation,
   automatic gain), set input level to about 70 to 100 %. Noise suppression removes steady tones: it will delete the beeps.
3. Choose **Decoder, [1] Listen**. The status should say "Listening" and the level bar should move when you talk.

**Laptop 1 (sender)**

1. Start the program, **Encoder, [2] Type a message**, type e.g. `HELLO FROM LAPTOP ONE`, Enter, Enter, then `Y`.
2. Speaker volume at 60 to 80 %. Put the laptops 20 to 50 cm apart, speaker facing the other laptop's microphone,
   in a reasonably quiet room.

Laptop 2 shows the letters as the beeps arrive. For the keying demo use **Encoder, [3] Live spacebar key** on laptop 1
and tap out your message.

---

## 5. How it works (short)

* **Sending**: each character becomes dots and dashes (assembly: `asm/encoder/text.asm`, table in `asm/common/morse_table.asm`); each dot or dash becomes a sine beep of 1 or 3
  units, with silences of 1, 3 or 7 units between elements, letters and words. The list of beeps and silences is built by `mw_notation_to_runs`, the beeps are synthesised by
  `mw_synth_tone` / `mw_apply_fade`, and the WAV header is written by `mw_wav_header` (all assembly).
* **Receiving**: audio is cut into 5 ms frames. The assembly Goertzel filter measures how much energy is at the beep
  pitch; the last 64 on/off frames are kept in one register (`bits.asm`); frames with a beep become runs of tone and silence; the decoder estimates the sender's speed from the runs
  (so uneven hand keying works), groups beeps into letters, and looks them up in the table.

Details: `docs/MORSE.md` (signal and decoder), `docs/ASSEMBLY.md` (the assembly routines and calling convention).

---

## 6. Tests

`ctest --test-dir build` runs six programs (about 20 seconds):

| Test | What it checks |
|---|---|
| `morse` | table: all 54 entries unique and decodable, text to notation, skipped characters |
| `asm` | every assembly routine against a C reference, edge cases, and the register-preservation (ABI) contract |
| `modules` | the syllabus modules against C references: table and records, iterative vs recursive packing, unpack round trip for all codes, binary/hex, text to notation (random strings, tiny buffers), timeline, WAV header bytes, endian helpers, bit routines (20000 random values), ABI contract of every exported routine, 8 threads at once (Linux) |
| `encoder` | exact timing in samples (dot 1, dash 3, gaps 1/3/7 units; "PARIS PARIS" = 93 units), silence, fades, pitch, 6 sample rates, error cases, WAV and text file I/O |
| `decoder` | round trips of 5 messages at 9 speeds, every supported character, a 2000-character message, 6 sample rates, 7 pitches and pitch detection, volume 3 to 100 %, distortions, noise sweep, combined channel, speed change, block-size independence, silence/noise/interference, impossible patterns, truncated audio |
| `keying` | the live-key tone (no clicks), the toggle fallback, and 20 simulated humans per setting |

The suite also passes under AddressSanitizer and UBSan.

---

## 7. Troubleshooting

| Symptom | Try |
|---|---|
| `MorseWave's menu needs a real terminal` | Use `./run` (needs `winpty`: `pacman -S winpty`), or Windows Terminal / PowerShell |
| Live audio "not available" / "no PortAudio" | Re-run `cmake -S . -B build -G Ninja` in the **MINGW64** shell and read the PortAudio line; `pacman -S mingw-w64-x86_64-portaudio` |
| `The code execution cannot proceed because libportaudio-2.dll was not found` | Start with `./run`, or add `C:\msys64\mingw64\bin` to PATH |
| Decoder stays on "Waiting for beeps" | Check the input level bar moves. Raise the sender's volume, move closer, raise *Sensitivity* (7 to 9), make sure both pitches match, disable microphone enhancements |
| "No sound from the microphone" | Wrong input device (Settings), or Windows Settings > Privacy > Microphone > allow desktop apps |
| Level bar moves but no beeps | Pitch mismatch, or the microphone is filtering the tone. Press `R`, then decode the saved `.wav` with menu [2] |
| Letters wrong at the very start only | Set *Speed* on the receiver close to the sender's speed |
| Many `#` characters | The beeps are too uneven or overlapped by echo. Send slower, put the laptops closer, reduce room echo |
| Spacebar keying: the beep seems late | Windows audio adds a little delay. Only the delay, not the beep lengths, is affected |
| Live keying does nothing in Windows Terminal | Keep the window focused while keying |
| Playback too loud | Lower *Volume* in Settings, or save the `.wav` and decode it with menu [2] without playing |

If a live test fails, press `R` in the decoder, then decode that recording: if the beeps are audible in the
`.wav` and decode fine, the live path has a problem; if they are missing, the sound never reached the microphone.

---

## 8. Supported characters

Letters (upper and lower case), digits, space/new line (word gap) and

    . , ? ' ! / ( ) & : ; = + - _ " $ @

Everything else (for example `# % * < > [ ] { } ~` and non-English letters) has no Morse code in this table
and is skipped, with a warning in the encoder.

---

## 9. Measured behaviour and limitations (simulation, 44.1 kHz, 15 WPM unless stated)

| Condition | Result |
|---|---|
| Speeds 5 to 40 WPM, 5 messages each | all exact |
| Sample rates 8 to 96 kHz, pitches 400 to 2400 Hz | exact |
| Volume 3 % to 100 % (noise free) | exact |
| White noise, SNR +30 down to **-6 dB** (5 runs each) | exact. At **-9 dB and below it fails** (about 45 wrong characters of 55) |
| Band-limit 300 to 3000 Hz, DC offset, hard clipping, 50 Hz hum, an interfering tone at -9 dB | exact |
| Moderate room echo (10, 30, 90 ms) and (30, 60 ms) | exact |
| **Strong echo** (reflection -6 dB at 50 ms plus -9 dB at 100 ms) | **fails** (about 50 errors) |
| Combined: band limit + echo + quiet + noise + hum + 48 kHz sound card + clock error, 10 runs | all exact |
| Perfectly regular key | exact |
| Simulated human, timing spread 6 % | 20 of 20 exact |
| Simulated human, spread 12 %, speed drift 10 % | about 75 to 95 % of messages exact, worst case 2 wrong characters of 43 |
| Simulated human, spread 20 %, drift 15 % (very sloppy) | about 5 wrong characters of 43 on average, worst 9 |

Other limits:

* The first letters of a **live** transmission depend on the speed guess; a sender far from it may get wrong
  letters at the start. WAV files are decoded in two passes and do not have this problem.
* A sudden large speed change inside a message can misread one letter.
* Morse has no error correction. A wrong or missing beep gives a wrong letter. No checksum.
* Messages are limited to 20 minutes of audio; text files to 1 MB; the `R` recording to 5 minutes.
* Only 16-bit PCM `.wav` files are read (mono or stereo).
* Prosigns (for example SK, AR) and non-English alphabets are not supported.
* Real devices can behave differently from the model: laptop microphones with automatic gain control or noise
  suppression, very small speakers with weak response near 800 Hz (try 1000 to 1500 Hz in Settings), loud fans.

---

## 10. Project layout

    CMakeLists.txt  ./run  README.md  LICENSE
    asm/                    assembly (NASM)
      common/               mw_abi.inc  morse_table.asm
      encoder/              synth.asm  text.asm  timeline.asm  wavhdr.asm
      decoder/              detect.asm  letters.asm  bits.asm
    c/                      C
      common/               common.c  morse.c  wav.c
      encoder/              encoder.c
      decoder/              decoder.c
      audio/                audio_output.c  audio_input.c  keyboard.c
      ui/                   main.c  ui.c  ui_encoder.c  ui_decoder.c  ui_chart.c  settings.c  terminal.c
    include/                headers (asm_interface.h is the C view of all assembly routines)
    tests/                  test_morse.c test_asm.c test_modules.c test_encoder.c test_decoder.c test_keying.c
                            channel.h abi_probe.asm test_util.h
    docs/                   MORSE.md ASSEMBLY.md  (ASSEMBLY.md maps each syllabus topic to its code)
    samples/                message.txt sample_message.wav

Third-party code: **PortAudio** (microphone and speaker). Nothing else is bundled. The C standard library,
`libm` and (on Windows) `winmm` come with the compiler/OS.

License: MIT (see `LICENSE`).
