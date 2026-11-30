#include <string.h>
#include "prop.h"
#include "kprintf.h"

static char out[8192];
static size_t out_len;

static void capture(char c) {
    if (out_len < sizeof(out) - 1)
        out[out_len++] = c;
}

/* ops: 0 literal char, 1 %d, 2 %u, 3 %x, 4 %X, 5 %c, 6 %s, 7 %%.
 * kprintf must print what the host's snprintf prints for the same call. */
static enum theft_trial_res prop_kprintf_matches_snprintf(struct theft *t, void *arg) {
    (void)t;
    const struct op_seq *seq = arg;
    static char want[8192];
    size_t want_len = 0;
    out_len = 0;
    kprintf_init(capture);

    for (size_t k = 0; k < seq->n; k++) {
        uint32_t v = seq->ops[k].arg;
        char printable = (char)(' ' + v % 95);
        char lit[2] = { printable == '%' ? '#' : printable, '\0' };
        char str[5] = { (char)('a' + v % 26), (char)('a' + v / 26 % 26),
                        (char)('A' + v / 676 % 26), (char)('0' + v / 17576 % 10), '\0' };
        char *dst = want + want_len;
        size_t room = sizeof(want) - want_len;
        int n;
        switch (seq->ops[k].kind) {
        case 0: kprintf(lit);              n = snprintf(dst, room, "%s", lit); break;
        case 1: kprintf("%d", (int32_t)v); n = snprintf(dst, room, "%d", (int32_t)v); break;
        case 2: kprintf("%u", v);          n = snprintf(dst, room, "%u", v); break;
        case 3: kprintf("%x", v);          n = snprintf(dst, room, "%x", v); break;
        case 4: kprintf("%X", v);          n = snprintf(dst, room, "%X", v); break;
        case 5: kprintf("%c", printable);  n = snprintf(dst, room, "%c", printable); break;
        case 6: kprintf("%s", str + v % 4); n = snprintf(dst, room, "%s", str + v % 4); break;
        default: kprintf("%%");            n = snprintf(dst, room, "%%"); break;
        }
        want_len += (size_t)n;
    }
    PROP_CHECK(out_len == want_len && memcmp(out, want, want_len) == 0);
    return THEFT_TRIAL_PASS;
}

int main(void) {
    struct op_shape shape = { .len_bits = 7, .kind_bits = 3, .arg_bits = 32 };
    return prop_check("kprintf prints what snprintf prints",
                      prop_kprintf_matches_snprintf, &shape, 500);
}
