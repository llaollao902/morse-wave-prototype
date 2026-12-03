/* ui_chart.c -- the "Morse chart" screen.
 *
 * Shows every character of the table with its pattern and the number the decoder
 * packs the pattern into.  All of the conversions on this screen are assembly:
 *   mw_morse_record      the table record (array indexing)
 *   mw_pack_pattern      dots/dashes -> number          (shift + OR loop)
 *   mw_unpack_pattern    number -> dots/dashes          (BSR + BT)
 *   mw_format_binary     number -> 9 binary digits      (BT + ADC)
 *   mw_format_hex        number -> 3 hex digits         (digit table)
 */
#include "ui.h"
#include "asm_interface.h"
#include <stdio.h>
#include <string.h>

#define ROWS_PER_COL 14
#define PER_PAGE     (2 * ROWS_PER_COL)

static void cell(int index, char *out, size_t cap)
{
    const char *rec = mw_morse_record((size_t)index);
    if (!rec) { out[0] = '\0'; return; }
    char pat[16], bin[16], hex[8];
    uint32_t code = mw_pack_pattern(rec + 1, strlen(rec + 1));
    mw_unpack_pattern(code, pat);                       /* round trip: shown pattern comes from the number */
    mw_format_binary(code, 9, bin);
    mw_format_hex(code, 3, hex);
    snprintf(out, cap, C_BOLD "%c" C_RESET "  %-8s %s  0x%s %3u", rec[0], pat, bin, hex, (unsigned)code);
}

void ui_chart(void)
{
    int total = mw_morse_count(), pages = (total + PER_PAGE - 1) / PER_PAGE, page = 0;
    for (;;) {
        ui_clear();
        ui_header("Morse chart");
        ui_line(7, C_DIM "   %-3s%-9s%-11s%-6s%-3s    %-3s%-9s%-11s%-6s%-3s" C_RESET,
                "ch", "pattern", "binary", "hex", "dec", "ch", "pattern", "binary", "hex", "dec");
        for (int r = 0; r < ROWS_PER_COL; r++) {
            char a[96] = "", b[96] = "";
            int i = page * PER_PAGE + r;
            if (i < total) cell(i, a, sizeof a);
            if (i + ROWS_PER_COL < total) cell(i + ROWS_PER_COL, b, sizeof b);
            ui_line(8 + r, "   %s%*s%s", a, a[0] ? 4 : 0, "", b);
        }
        ui_line(23, C_DIM "   The number is the pattern with dot = 0, dash = 1 and a leading 1 as a marker (page %d/%d)" C_RESET, page + 1, pages);
        ui_footer(pages > 1 ? "N / P = next / previous page    any other key = back" : "any key = back");
        term_flush();
        int k = ui_wait_key();
        if ((k == 'n' || k == 'N') && page + 1 < pages) page++;
        else if ((k == 'p' || k == 'P') && page > 0) page--;
        else if (k != 'n' && k != 'N' && k != 'p' && k != 'P') return;
    }
}
