/* prints fxeq.c's coefficients for every (shelf, freq, gain) as payloads; eqcheck.py compares */
#include <stdio.h>
#include "../c/fxeq.h"
int main(void)
{
    for (int k = 0; k < 2; k++)
        for (int f = 0; f < (k ? 9 : 20); f++)
            for (int g = -36; g <= 36; g++) {
                fxl_coef c[3];
                (k ? fxl_high_shelf : fxl_low_shelf)(f, g, c);
                printf("%d %d %d", k, f, g);
                for (int i = 0; i < 3; i++) printf(" %d,%d,%05X", c[i].value, c[i].shift, fxl_coef_payload(c[i]));
                printf("\n");
            }
    for (int f = 0; f < 27; f++)
        for (int q = 0; q < 6; q++)
            for (int g = 0; g <= 30; g++) {
                fxl_coef c[7];
                fxl_peak(f, q, g, c);
                printf("2 %d %d %d", f, q, g);
                for (int i = 0; i < 7; i++) printf(" %d,%d,%05X", c[i].value, c[i].shift, fxl_coef_payload(c[i]));
                printf("\n");
            }
    return 0;
}
