# MorseWave: signal and decoding design

## 1. What is sent

Standard international Morse timing ("PARIS" timing). One **unit** is the length of a dot:

    unit = 1.2 / WPM seconds          (15 WPM -> 80 ms)

| element                                   | length                |
|-------------------------------------------|-----------------------|
| dot (short beep)                          | 1 unit                |
| dash (long beep)                          | 3 units               |
| silence between beeps of one letter       | 1 unit                |
| silence between letters                   | 3 units               |
| silence between words                     | 7 units               |

A beep is a pure sine tone (default **800 Hz**). Each beep has a 5 ms linear fade-in and
fade-out, so there are no key clicks. The WAV file has 1 s of silence before and after the
message (so a speaker that wakes up slowly does not cut the first beep).

Audio format of the files: mono, 16-bit PCM, 44100 Hz (the decoder reads any rate from
8 kHz to 192 kHz).

There is **no protocol, header or error correction**: the message is just the beeps. That is
what Morse code is, and it is why the decoder has to be tolerant.

## 2. The character table

`asm/common/morse_table.asm`. 26 letters, 10 digits and 18 punctuation marks:

    . , ? ' ! / ( ) & : ; = + - _ " $ @

Characters with no Morse code (for example `# % * < > [ ] { } ~`) are skipped by the
encoder, which tells the user which ones. Lower case is sent as upper case. Spaces and new
lines become word gaps. A pattern the decoder cannot match to any character is printed as `#`.

## 3. Decoding

The decoder (`c/decoder/decoder.c`) is a streaming state machine, so the same code decodes a WAV
file and the live microphone. Audio can arrive in blocks of any size.

1. **Frames.** The audio is cut into 5 ms frames. For each frame the assembly routines compute
   the energy at the beep pitch (`mw_goertzel_power`) and the total energy (`mw_signal_stats`).
2. **Beep or not.** A frame contains a beep when
   * the pitch holds a reasonable share of the frame's energy ("dominance"; a pure tone is 1,
     random noise about 0.01),
   * it is louder than an absolute floor and than 45 % of the loudest recent beep (so
     echoes and a distant quiet sender are handled), and
   * it stands out at least 3x over the background level at that pitch, which the decoder
     learns between beeps.
   A change of state must last 2 frames (10 ms), and a beep shorter than 15 ms is thrown away as
   noise.
3. **Runs.** Consecutive frames become runs: *beep of N frames*, *silence of N frames*.
4. **Speed.** The speed of the sender is not assumed. After every run the decoder looks at the
   last 24 runs and chooses the unit length `u` that best explains them: beeps close to 1u or 3u,
   silences close to 1u, 3u or 7u (a robust least-squares fit on the logarithm of the lengths,
   with a weak preference for the previous value). This lets it follow a sender whose
   speed is not exactly the Settings value.
5. **Letters and words.** Beeps accumulate into a letter. A silence longer than 2u ends the
   letter, longer than 5u ends the word. A beep of 2u or more is a dash, otherwise a dot. The
   dots and dashes are packed into a small number by the recursive assembly routine `mw_pack_pattern_rec` and looked up
   in the table. The letter is output as soon as the pause is long enough, so live decoding
   does not wait for the next beep.
6. **WAV files are decoded twice.** The whole recording is available, so a first pass learns the
   typical speed and a second pass starts from it. A live decoder has to guess the speed at
   the start (the *Speed* setting) and corrects itself after a few letters.

### Known limits of the method

* *T T T* (dashes with letter gaps) and *S* (dots with short gaps) have identical timing up to
  a global speed, so the very first letters of a live transmission depend on the speed guess.
* An abrupt change of speed in the middle of a message can misread the letter at the change.
* Echo that is both long and strong (a reflection about as loud as the beep, 50 ms later) fills
  the gaps and defeats the decoder. See the README for measured numbers.
