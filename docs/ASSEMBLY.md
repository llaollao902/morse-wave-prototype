# Assembly routines (NASM, x86-64)

The assembly is about 1400 lines (the C side about 2500), and each file is organised around
a topic of the CMSC 131 syllabus. The C code does the file handling, menus and audio devices
and calls these routines for the actual computation.

    asm/common/   mw_abi.inc  morse_table.asm
    asm/encoder/  synth.asm  text.asm  timeline.asm  wavhdr.asm
    asm/decoder/  detect.asm  letters.asm  bits.asm

## Syllabus topic -> where it is used

| Syllabus topic | Where | What it does there |
|---|---|---|
| Number systems | `morse_table.asm` `mw_format_binary`, `mw_format_hex` | binary and hexadecimal text for the Morse chart screen (menu item 4) |
| Numbers in assembly | `morse_table.asm` pack routines, `wavhdr.asm`, `synth.asm` | a pattern is a number (dot 0, dash 1, leading 1); WAV sizes with `lea`; Q15/Q16 fixed point |
| Control structures | `text.asm` (while, if / else-if, break), `timeline.asm` (switch as a compare chain), every loop | each file shows the C equivalent in its comments |
| Shift operations | `bits.asm` `mw_bits_push`, packers, `synth.asm` | `shl` pushes a bit into the history, `shl`/`or` builds the pattern number, `shr` indexes the sine table |
| Boolean bitwise operations | `bits.asm`, `text.asm` flags, `morse_table.asm` | `and`/`or`/`xor`/`neg`: run length of equal bits, two yes/no flags in one register |
| Bit operations | `bits.asm` `mw_bits_run_length` (`bsf`), `mw_bits_popcount` (parallel count), `morse_table.asm` `mw_unpack_pattern` (`bsr`, `bt`) | the decoder keeps the last 64 frames in one register |
| Big and little endian | `wavhdr.asm` | WAV is little endian (a plain `mov` writes it); `bswap` helpers read and write big endian; `mw_endian_probe` checks the machine |
| Indirect addressing | all array code, e.g. `mov edx, [rdi + rcx*8 + 4]` | base + scaled index + displacement |
| The stack | `morse_table.asm` recursion, saved registers in every routine, `text.asm` keeps a pointer on the stack | `push`/`pop`, stack frames |
| CALL / RET and calling conventions | `mw_abi.inc` | one source supports System V (Linux) and Microsoft x64 (Windows) |
| Multi-module programs | 8 `.asm` files plus 9 C files | `text.asm` calls `mw_morse_pattern_i` in `morse_table.asm` through `extern` |
| Interfacing assembly with C | `include/asm_interface.h` | prototypes, struct layouts checked with `static_assert`, 25 exported routines |
| Reentrant subprograms | all routines | no writable global state except the one-time table build; `tests/test_modules.c` runs 8 threads at once on Linux |
| Recursive subprograms | `morse_table.asm` `mw_pack_pattern_rec`, used by `mw_morse_char` | non-tail recursion: the last symbol is handled after the recursive call returns |
| Arrays | table records (10 bytes each), `by_char` and `by_code` lookup arrays, run records, frame lengths | indexing, fixed-size records |
| Strings | `text.asm` (scan, measure, copy with `rep movsb`), `letters.asm`, `timeline.asm` | NUL-terminated strings |

## Routines

| Routine | File | What it does | Used by |
|---|---|---|---|
| `mw_morse_init()` | morse_table | builds the two lookup arrays (also done lazily on first use) | `main`, tests |
| `mw_morse_count()`, `mw_morse_record(i)` | morse_table | table size; address of record `i` | chart screen, tests |
| `mw_morse_pattern(ch)` | morse_table | character -> pattern string, letters case-insensitive | encoder |
| `mw_morse_char(pattern, len)` | morse_table | pattern -> character (recursive pack, then array lookup) | decoder |
| `mw_pack_pattern(s, len)` | morse_table | `".-.."` -> 2..511, iterative | table build, chart |
| `mw_pack_pattern_rec(s, len)` | morse_table | same result, recursive | `mw_morse_char` |
| `mw_unpack_pattern(code, out)` | morse_table | number -> `".-.."` using `bsr` and `bt` | chart |
| `mw_format_binary(v, n, out)`, `mw_format_hex(v, n, out)` | morse_table | number -> digits | chart |
| `mw_morse_encode_asm(text, out, cap, skipped)` | text | text -> notation (`"... --- ... / .. "`), counts unknown characters | encoder |
| `mw_notation_to_runs(nt, runs, beeps)`, `mw_runs_total_units(runs, n)` | timeline | notation -> array of (beep or silence, units) | encoder |
| `mw_synth_tone(out, n, osc)` | synth | direct digital synthesis: 4096-entry Q15 sine table, 32-bit phase accumulator | encoder, live key |
| `mw_apply_fade(buf, n, ramp)` | synth | linear fade-in/out so a beep has no click | encoder |
| `mw_ramp_gain(buf, n, ramp)` | synth | per-sample gain gliding to a target | live spacebar key |
| `mw_wav_header(out, n, rate)` | wavhdr | the 44-byte header | WAV writer |
| `mw_load_le16/le32`, `mw_load_be32`, `mw_store_be32`, `mw_bswap32`, `mw_endian_probe` | wavhdr | byte-order helpers | WAV reader, tests |
| `mw_goertzel_power(x, n, coeff, power)` | detect | energy of one frequency in a block | decoder (every 5 ms frame) |
| `mw_signal_stats(x, n, out)` | detect | sum of squares and peak | decoder |
| `mw_bits_push`, `mw_bits_run_length`, `mw_bits_popcount` | bits | 64-frame on/off history; confirms a state change after 2 equal frames | decoder |
| `mw_beeps_to_pattern(frames, n, dash_at, out)` | letters | beep lengths -> dots and dashes with `cmp` + `adc` | decoder |

## Goertzel in one paragraph

To know how much of a 800 Hz tone is in a 5 ms block you do not need a full FFT. The recurrence
`s0 = x + c*s1 - s2` with `c = 2*cos(2*pi*f/fs)`, run over the block, followed by
`power = s1^2 + s2^2 - c*s1*s2`, equals the squared magnitude of the DFT at frequency `f`. It
costs one multiply per sample.

## Calling convention

One source supports both Linux (System V) and Microsoft x64 (Windows). Every exported routine takes at
most 4 integer/pointer arguments and returns an integer in RAX. `MW_ENTER` (in `mw_abi.inc`)
moves the first four arguments to RDI, RSI, RDX, RCX on both ABIs (saving RDI/RSI on Windows
where they are callee-saved); `MW_LEAVE` undoes it.
A routine may clobber RAX, RCX, RDX, RSI, RDI, R8-R11 and XMM0-XMM5, and preserves RBX, RBP,
R12-R15 and XMM6-XMM15.

Routines that call each other inside assembly use *internal* entry points named `*_i`
(`mw_morse_pattern_i`, `mw_pack_rec_i`, ...): arguments already in RDI, RSI, RDX, RCX on both systems,
no C involved. The exported routine is only `MW_ENTER`, `call x_i`, `MW_LEAVE`.

## Tests

`tests/abi_probe.asm` loads canary values into every callee-saved register, calls a routine with
the native convention and reports which registers changed. `tests/test_asm.c` and
`tests/test_modules.c` run it for every exported routine and compare each routine with a plain C
reference (random inputs for the string, array and bit routines).

What is **not** verified: the Windows calling-convention path has been assembled (`-f win64`) and the
program cross-compiled, but never run, because there is no Windows machine here.
