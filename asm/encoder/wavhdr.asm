; =============================================================================
; wavhdr.asm  --  the WAV file header, and little/big endian conversions
; =============================================================================
;
; Syllabus topics used here
;   * Big and little endian : a WAV header stores every number least significant
;     byte first (little endian), which is also how an x86 stores a dword, so a
;     plain MOV writes it correctly.  The routines at the end convert to and from
;     big endian with BSWAP and show the byte order explicitly.
;   * Numbers in assembly   : sizes are computed with LEA (x*2, x+36)
;   * Arrays/strings        : the header is a 44-byte array written field by field
; =============================================================================

%include "mw_abi.inc"

section .text

MW_GLOBAL mw_wav_header
MW_GLOBAL mw_load_le16
MW_GLOBAL mw_load_le32
MW_GLOBAL mw_load_be32
MW_GLOBAL mw_store_be32
MW_GLOBAL mw_bswap32
MW_GLOBAL mw_endian_probe

; -----------------------------------------------------------------------------
; void mw_wav_header(uint8_t *out, uint32_t nsamples, uint32_t rate)
;
;   Writes the 44-byte header of a mono, 16-bit PCM WAV file with `nsamples`
;   samples at `rate` Hz.
;
;     offset  size  field
;        0     4    "RIFF"
;        4     4    file size - 8            = 36 + data bytes
;        8     4    "WAVE"
;       12     4    "fmt "
;       16     4    16                        (size of this chunk)
;       20     2    1                         (PCM)
;       22     2    1                         (channels)
;       24     4    sample rate
;       28     4    bytes per second          = rate * 2
;       32     2    2                         (bytes per frame)
;       34     2    16                        (bits per sample)
;       36     4    "data"
;       40     4    data bytes                = nsamples * 2
;
;   A character constant such as 'RIFF' is stored with the first letter in the
;   lowest byte, i.e. exactly the byte order of the file.
; -----------------------------------------------------------------------------
mw_wav_header:
    MW_ENTER
    mov     esi, esi                    ; nsamples (zero-extend)
    lea     eax, [rsi*2]                ; eax = data bytes
    lea     ecx, [rax + 36]             ; ecx = RIFF chunk size
    mov     dword [rdi],      'RIFF'
    mov     dword [rdi + 4],  ecx
    mov     dword [rdi + 8],  'WAVE'
    mov     dword [rdi + 12], 'fmt '
    mov     dword [rdi + 16], 16
    mov     word  [rdi + 20], 1
    mov     word  [rdi + 22], 1
    mov     dword [rdi + 24], edx
    lea     ecx, [rdx*2]                ; byte rate = rate * 2
    mov     dword [rdi + 28], ecx
    mov     word  [rdi + 32], 2
    mov     word  [rdi + 34], 16
    mov     dword [rdi + 36], 'data'
    mov     dword [rdi + 40], eax
    mov     eax, 44
    MW_LEAVE

; uint32_t mw_load_le16(const uint8_t *p)   bytes p[0] (low), p[1] (high)
mw_load_le16:
    MW_ENTER
    movzx   eax, word [rdi]
    MW_LEAVE

; uint32_t mw_load_le32(const uint8_t *p)   bytes p[0] (lowest) .. p[3] (highest)
mw_load_le32:
    MW_ENTER
    mov     eax, [rdi]
    MW_LEAVE

; uint32_t mw_load_be32(const uint8_t *p)   bytes p[0] (HIGHEST) .. p[3] (lowest)
mw_load_be32:
    MW_ENTER
    mov     eax, [rdi]
    bswap   eax                         ; reverse the four bytes
    MW_LEAVE

; void mw_store_be32(uint8_t *p, uint32_t v)   writes the highest byte first
mw_store_be32:
    MW_ENTER
    mov     eax, esi
    bswap   eax
    mov     [rdi], eax
    MW_LEAVE

; uint32_t mw_bswap32(uint32_t v)   0x11223344 -> 0x44332211
mw_bswap32:
    MW_ENTER
    mov     eax, edi
    bswap   eax
    MW_LEAVE

; -----------------------------------------------------------------------------
; uint32_t mw_endian_probe(void)
;   Stores the dword 0x01020304 on the stack and reads back its FIRST byte.
;   Little endian gives 4 (lowest byte first), big endian would give 1.
; -----------------------------------------------------------------------------
mw_endian_probe:
    sub     rsp, 8
    mov     dword [rsp], 0x01020304
    movzx   eax, byte [rsp]
    add     rsp, 8
    ret

MW_NOEXEC_STACK
