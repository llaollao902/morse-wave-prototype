/* test_morse.c -- the Morse table and text conversion. */
#include "test_util.h"
#include "morse.h"

static void check_encode(const char *text, const char *want)
{
    char buf[512];
    mw_morse_encode(text, buf, sizeof buf, NULL, NULL, 0);
    CHECK(strcmp(buf, want) == 0, "encode(\"%s\") = \"%s\", want \"%s\"", text, buf, want);
}

int main(void)
{
    TEST_BEGIN("morse table and text conversion");

    /* every table entry is unique, uses only . and -, and decodes back to itself */
    int n = mw_morse_table_size();
    CHECK(n == 54, "table has %d entries", n);
    for (int i = 0; i < n; i++) {
        int ch; const char *pat;
        mw_morse_table_entry(i, &ch, &pat);
        size_t len = strlen(pat);
        CHECK(len >= 1 && len <= MW_MORSE_MAX_ELEMENTS, "'%c' has %zu elements", ch, len);
        CHECK(strspn(pat, ".-") == len, "'%c' pattern '%s' has other characters", ch, pat);
        CHECK(mw_morse_char(pat, len) == ch, "'%c' (%s) does not decode back (got %d)", ch, pat, mw_morse_char(pat, len));
        CHECK(mw_morse_pattern(ch) && !strcmp(mw_morse_pattern(ch), pat), "pattern lookup for '%c'", ch);
        for (int j = i + 1; j < n; j++) {
            int c2; const char *p2;
            mw_morse_table_entry(j, &c2, &p2);
            CHECK(strcmp(pat, p2) != 0, "'%c' and '%c' share pattern %s", ch, c2, pat);
        }
    }

    /* well-known codes */
    CHECK(!strcmp(mw_morse_pattern('S'), "..."), "S");
    CHECK(!strcmp(mw_morse_pattern('O'), "---"), "O");
    CHECK(!strcmp(mw_morse_pattern('a'), ".-"), "lower case a");
    CHECK(!strcmp(mw_morse_pattern('0'), "-----"), "0");
    CHECK(!strcmp(mw_morse_pattern('('), "-.--."), "(");
    CHECK(!strcmp(mw_morse_pattern(')'), "-.--.-"), ")");
    CHECK(!strcmp(mw_morse_pattern('?'), "..--.."), "?");
    CHECK(!strcmp(mw_morse_pattern('@'), ".--.-."), "@");

    /* characters without a code, and bad patterns */
    CHECK(mw_morse_pattern('#') == NULL, "# has no code");
    CHECK(mw_morse_pattern('%') == NULL, "%% has no code");
    CHECK(mw_morse_pattern('*') == NULL, "* has no code");
    CHECK(mw_morse_pattern(-1) == NULL && mw_morse_pattern(300) == NULL, "out of range");
    CHECK(mw_morse_char("........", 8) == 0, "8 dots is not a character");
    CHECK(mw_morse_char("", 0) == 0, "empty pattern");
    CHECK(mw_morse_char("..-x", 4) == 0, "bad symbol");
    CHECK(mw_morse_char(".........", 9) == 0, "9 symbols");
    CHECK(mw_morse_supported('A') && mw_morse_supported(' ') && mw_morse_supported('\n') && !mw_morse_supported('#'), "supported");

    /* text -> notation */
    check_encode("SOS", "... --- ...");
    check_encode("sos", "... --- ...");
    check_encode("HI MOM", ".... .. / -- --- --");
    check_encode("  A   B  ", ".- / -...");
    check_encode("A\nB", ".- / -...");
    check_encode("(OK)", "-.--. --- -.- -.--.-");
    check_encode("A#B", ".- -...");                 /* unsupported character skipped */
    check_encode("###", "");
    check_encode("", "");

    char buf[64], bad[16];
    size_t skipped = 0;
    mw_morse_encode("A#B%C", buf, sizeof buf, &skipped, bad, sizeof bad);
    CHECK(skipped == 2, "skipped = %zu", skipped);
    CHECK(strchr(bad, '#') && strchr(bad, '%'), "bad list \"%s\"", bad);

    /* output buffer limit is respected */
    char tiny[8];
    size_t w = mw_morse_encode("HELLO WORLD", tiny, sizeof tiny, NULL, NULL, 0);
    CHECK(w < sizeof tiny && strlen(tiny) == w, "tiny buffer: wrote %zu", w);

    TEST_END();
}
