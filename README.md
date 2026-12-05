# MorseWave

Morse code over sound between two laptops, with no network. Written in **C and x86-64 assembly (NASM)**.

* **Encoder**: a text file or typed text becomes Morse beeps: a `.wav` file, the speaker, or both.
* **Decoder**: listens through the microphone, or decodes a `.wav` file without playing any sound.
* Letters, digits, punctuation and symbols such as `( ) & @ $` are supported (section 5).

## 1. Build and run

    git clone <this project>
    cd MorseWave
    make
    make check
    ./morsewave

`make` builds the program, `make check` builds and runs the tests (about 15 seconds). That is all.

`./run` does the same in one command: it builds if needed and starts the program (`./run check` runs the tests,
`./run encode --text "SOS" -o sos.wav` passes arguments through). In the MSYS2 window it also uses `winpty`.

**You need** `gcc`, `make`, `nasm` and, for the microphone and speaker, PortAudio:

* **Windows**: install MSYS2 from <https://www.msys2.org>, open the **"MSYS2 MINGW64"** shell (not UCRT64 or MSYS) and run

      pacman -S --needed mingw-w64-x86_64-gcc mingw-w64-x86_64-nasm make mingw-w64-x86_64-portaudio mingw-w64-x86_64-pkgconf winpty

  Then use `make` / `make check` as above, in a path **without spaces**. Start the program with `winpty ./morsewave`
  (the MSYS2 window is not a real Windows console; `winpty` fixes that). Or run `morsewave.exe` from Windows Terminal
  or PowerShell after adding `C:\msys64\mingw64\bin` to PATH.
* **Linux**: `sudo apt install build-essential nasm portaudio19-dev pkg-config`

If PortAudio is missing, `make` prints a warning and still builds: only `.wav` files work then.
`make clean` removes everything that was built.

### Honest status

| Part | Status |
|---|---|
| Text to Morse to WAV, WAV to text | **Works.** Tested. |
| Decoder with noise, echo, quiet signals, other sample rates, clock error | **Works within limits** (section 7), tested **in simulation** |
| Menus and screens | **Work.** Driven through a terminal emulator on Linux |
| Assembly routines | **Work on Linux**, compared with C references |
| Microphone and speaker (PortAudio) | Code complete. **Not verified with real laptops.** The first real two-laptop test is yours |
| Windows | Cross-compiled with MinGW, **never run on Windows**. That includes the Windows calling-convention path of the assembly |

The tests use a *software model* of speaker, room and microphone. They show the decoder is correct and robust against
the modelled problems. They do **not** prove your two laptops will hear each other: expect to tune volume, distance and
sensitivity (section 6).

## 2. Using the program

`./morsewave` opens the main menu:

    [1] Encoder     text -> Morse beeps
    [2] Decoder     Morse beeps -> text
    [3] Settings    speed, pitch, volume, sensitivity, audio devices
    [4] Morse chart every character with its pattern, binary and hex code
    [5] Exit

**Encoder**: `[1] Text file` (path of a `.txt`) or `[2] Type a message`. Both show the Morse code, warn about characters
that cannot be sent, ask where to save the `.wav` (Enter accepts `morse_<date>_<time>.wav`) and whether to play it
(after a 3 second countdown).

**Decoder**: `[1] Listen (microphone)` decodes live. Keys: `C` clear, `W` save the text, `R` save what the microphone
heard as a `.wav` (useful to diagnose a failed test), `Q` back. `[2] Decode a WAV file` reads the file directly,
**no sound is played**, and finds the pitch by itself.

**Settings**: speed (5 to 40 WPM; the live decoder uses it as its first guess), pitch (300 to 2500 Hz, default 800;
**both laptops must match**), volume, decoder sensitivity (1 strict to 9 faint, default 5), speaker and microphone.

**Without the menu:**

    ./morsewave encode --text "HELLO WORLD" -o hello.wav [--wpm 15] [--tone 800] [--volume 0.6]
    ./morsewave encode --file samples/message.txt -o message.wav
    ./morsewave decode hello.wav [--tone 800] [--sensitivity 5] [-o out.txt]
    ./morsewave devices

`samples/sample_message.wav` is a ready-made recording of `samples/message.txt`.

## 3. The two-laptop demonstration

Nothing connects the laptops except the air.

**Laptop 2 (receiver):** start the program and check *Settings* (same pitch as laptop 1, right microphone). In the
operating system's sound settings turn **off** microphone enhancements (noise suppression, echo cancellation, automatic
gain) and set the input level to 70 to 100 %: noise suppression deletes steady tones. Choose **Decoder, [1] Listen**;
the level bar should move when you talk.

**Laptop 1 (sender):** **Encoder, [2] Type a message**, type e.g. `HELLO FROM LAPTOP ONE`, Enter, Enter, `Y`.
Speaker volume 60 to 80 %, laptops 20 to 50 cm apart in a quiet room.

Laptop 2 shows the letters as the beeps arrive.

## 4. How it works

* **Sending**: text becomes dots and dashes (`asm/encoder/text.asm`, table in `asm/common/morse_table.asm`); the beeps and
  silences are listed by `mw_notation_to_runs`, synthesised by `mw_synth_tone` / `mw_apply_fade`, and the WAV header is
  written by `mw_wav_header`. Timing: dot 1 unit, dash 3, gaps 1 / 3 / 7 units; unit = 1.2 / WPM seconds.
* **Receiving**: audio is cut into 5 ms frames. The assembly Goertzel filter measures the energy at the beep pitch; the
  last 64 on/off frames are kept in one register (`bits.asm`); runs of tone and silence give the sender's speed,
  beeps are grouped into letters and looked up in the table.

More: `docs/MORSE.md` (signal and decoder), `docs/ASSEMBLY.md` (every assembly routine, mapped to the syllabus topics).

## 5. Supported characters

Letters (any case), digits, space and new line (word gap), and

    . , ? ' ! / ( ) & : ; = + - _ " $ @

Everything else (for example `# % * < > [ ] { } ~` and non-English letters) has no Morse code in this table and is
skipped, with a warning.

## 6. Troubleshooting

| Symptom | Try |
|---|---|
| "menu needs a real terminal" | Windows MSYS2: `winpty ./morsewave`, or use Windows Terminal / PowerShell |
| "No PortAudio" / live audio unavailable | Install PortAudio (section 1), then `make clean` and `make` |
| Decoder stays on "Waiting for beeps" | Check the level bar moves. Raise the sender's volume, move closer, raise *Sensitivity* (7 to 9), match both pitches, disable microphone enhancements |
| "No sound from the microphone" | Wrong input device (Settings), or allow desktop apps to use the microphone in the OS privacy settings |
| Level bar moves but no beeps | Pitch mismatch, or the microphone filters the tone. Press `R`, then decode the saved `.wav` with menu [2] |
| Letters wrong at the very start only | Set *Speed* on the receiver close to the sender's speed |
| Many `#` characters | Beeps too uneven or overlapped by echo. Send slower, move the laptops closer |
| Playback too loud | Lower *Volume*, or save the `.wav` and decode it with menu [2] without playing |

## 7. Measured behaviour and limitations (simulation, 44.1 kHz, 15 WPM unless stated)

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

## 8. Project layout

    Makefile  run  README.md  LICENSE
    asm/        assembly (NASM)
      common/   mw_abi.inc  morse_table.asm
      encoder/  synth.asm  text.asm  timeline.asm  wavhdr.asm
      decoder/  detect.asm  letters.asm  bits.asm
    c/          C
      common/   common.c  morse.c  wav.c
      encoder/  encoder.c
      decoder/  decoder.c
      audio/    audio_output.c  audio_input.c
      ui/       main.c  ui.c  ui_encoder.c  ui_decoder.c  ui_chart.c  settings.c  terminal.c
    include/    headers (asm_interface.h is the C view of the assembly routines)
    tests/      test_morse.c  test_asm.c  test_encoder.c  test_decoder.c  channel.h  test_util.h
    docs/       MORSE.md  ASSEMBLY.md
    samples/    message.txt  sample_message.wav

Third-party code: **PortAudio** (microphone and speaker). Nothing else is bundled.

License: MIT (see `LICENSE`).
