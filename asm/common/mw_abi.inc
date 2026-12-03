; =============================================================================
; mw_abi.inc  --  calling-convention glue shared by every MorseWave .asm file
; =============================================================================
;
; MorseWave targets two x86-64 calling conventions:
;
;   System V AMD64 (Linux/macOS):  args in  RDI, RSI, RDX, RCX, R8, R9
;   Microsoft x64  (Windows)    :  args in  RCX, RDX, R8,  R9   (+ shadow space)
;
; Every routine in this project takes AT MOST FOUR integer/pointer arguments and
; no floating-point arguments, so the only difference between the two ABIs is
; *which registers hold arguments 1-4*.  The MW_ENTER macro hides that:
;
;       after MW_ENTER, on BOTH ABIs:   arg1=RDI  arg2=RSI  arg3=RDX  arg4=RCX
;
; On Windows, RDI and RSI are callee-saved, so MW_ENTER pushes them and
; MW_LEAVE pops them.  On Linux MW_ENTER/MW_LEAVE cost nothing.
;
; Register contract of every MorseWave routine (valid on both ABIs):
;   * may clobber : RAX RCX RDX RSI RDI R8-R11, XMM0-XMM5, RFLAGS
;   * preserves   : RBX RBP R12-R15  (routines that need more registers push them)
;                   XMM6-XMM15  (never touched)
;   * return value: integer in RAX (EAX), nothing in XMM0
;   * stack       : routines never call other functions and never need the
;                   Windows shadow space; the direction flag is never changed.
;
; =============================================================================

default rel

%ifidn __OUTPUT_FORMAT__, win64
  %define MW_WIN64 1
%endif

; MW_GLOBAL name : export a function symbol (adds ELF type info on Linux)
%macro MW_GLOBAL 1
  %ifidn __OUTPUT_FORMAT__, elf64
    global %1:function
  %else
    global %1
  %endif
%endmacro

; MW_ENTER : normalise the first four arguments into RDI, RSI, RDX, RCX
%macro MW_ENTER 0
  %ifdef MW_WIN64
    push    rdi
    push    rsi
    mov     rdi, rcx          ; arg1
    mov     rsi, rdx          ; arg2
    mov     rdx, r8           ; arg3
    mov     rcx, r9           ; arg4
  %endif
%endmacro

; MW_LEAVE : undo MW_ENTER and return
%macro MW_LEAVE 0
  %ifdef MW_WIN64
    pop     rsi
    pop     rdi
  %endif
    ret
%endmacro

; Mark the stack as non-executable on ELF targets (avoids linker warnings).
%macro MW_NOEXEC_STACK 0
  %ifidn __OUTPUT_FORMAT__, elf64
    section .note.GNU-stack noalloc noexec nowrite progbits
  %endif
%endmacro

; MW_RODATA : start a read-only data section (the name differs between ELF and PE/COFF)
%macro MW_RODATA 0
  %ifidn __OUTPUT_FORMAT__, win64
    section .rdata align=16
  %else
    section .rodata align=16
  %endif
%endmacro

; -----------------------------------------------------------------------------
; INTERNAL CONVENTION (assembly calling assembly, possibly in another module)
; -----------------------------------------------------------------------------
; Routines whose name ends in _i are not callable from C.  They are entered with
; the arguments ALREADY in RDI, RSI, RDX, RCX (the state after MW_ENTER) on both
; operating systems, return in RAX, may clobber RAX RCX RDX RSI RDI R8-R11, and
; preserve RBX RBP R12-R15.  They never call C, so no Windows shadow space is
; needed.  The exported (C-callable) routine is a thin shell:
;
;       mw_xxx:   MW_ENTER
;                 call  mw_xxx_i
;                 MW_LEAVE
;
; Offsets inside the structures shared with C (see include/asm_interface.h)
%define OSC_PHASE        0
%define OSC_PHASE_INC    4
%define OSC_AMPLITUDE    8
%define OSC_LUT          16
%define OSC_LUT_SHIFT    20       ; 32-bit phase -> 12-bit table index
%define RAMP_GAIN        0
%define RAMP_TARGET      4
%define RAMP_STEP        8
