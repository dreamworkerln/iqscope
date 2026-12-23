#include <fenv.h>
#include <float.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

extern long double scale(unsigned char level);

int main(void) {
    _Static_assert(LDBL_MANT_DIG == 64 && sizeof(long double) == 16, "requires x86-64 x87 long double");
    feclearexcept(FE_ALL_EXCEPT);
    volatile long double result = scale(3);
    long double value = result;
    unsigned char raw[sizeof value];
    memcpy(raw, &value, sizeof raw);
    const int integer_bit = raw[7] >> 7;
    const int expected = value == (0.9L * 8.0L);
    const int invalid = (fetestexcept(FE_INVALID) & FE_INVALID) != 0;
    printf("expected=%d FE_INVALID=%d integer_bit=%d raw=", expected, invalid, integer_bit);
    for (int i = 9; i >= 0; --i) printf("%02x", (unsigned)raw[i]);
    putchar('\n');
    return !(expected && !invalid && integer_bit);
}
