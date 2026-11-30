#include "clock.h"

int64_t oscillator_time(const struct oscillator *o, uint64_t raw_us) {
    int64_t raw = (int64_t)raw_us;
    return raw + raw * o->ppm / 1000000 + o->offset_us;
}

void clock_sync_init(struct clock_sync *s) {
    s->count = 0;
    s->next = 0;
    s->anchor_x = 0;
    s->anchor_y = 0;
    s->rate = 1.0;
}

int64_t clock_sync_time(const struct clock_sync *s, int64_t local) {
    return s->anchor_y + (int64_t)(s->rate * (double)(local - s->anchor_x));
}

/* Weighted least squares, in coordinates relative to the newest sample */
static void refit(struct clock_sync *s, int64_t x0, int64_t y0) {
    double sw = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (int i = 0; i < s->count; i++) {
        sw += s->weight[i];
        sx += s->weight[i] * (double)(s->x[i] - x0);
        sy += s->weight[i] * (double)(s->y[i] - y0);
    }
    double mx = sx / sw, my = sy / sw;
    for (int i = 0; i < s->count; i++) {
        double dx = (double)(s->x[i] - x0) - mx;
        double dy = (double)(s->y[i] - y0) - my;
        sxx += s->weight[i] * dx * dx;
        sxy += s->weight[i] * dx * dy;
    }
    s->rate = sxx > 0 ? sxy / sxx : 1.0;
    s->anchor_x = x0 + (int64_t)mx;
    s->anchor_y = y0 + (int64_t)my;
}

int64_t clock_sync_add(struct clock_sync *s, int64_t t1, int64_t t2,
                       int64_t t3, int64_t t4, uint32_t *half_rtt) {
    int64_t x = t1 + (t4 - t1) / 2;
    int64_t y = t2 + (t3 - t2) / 2;
    int64_t rtt = (t4 - t1) - (t3 - t2);
    *half_rtt = rtt > 0 ? (uint32_t)(rtt / 2) : 0;

    int64_t error = s->count ? y - clock_sync_time(s, x) : 0;
    double h = (double)*half_rtt + 1.0;
    s->x[s->next] = x;
    s->y[s->next] = y;
    s->weight[s->next] = 1.0 / (h * h);
    s->next = (s->next + 1) % SYNC_WINDOW;
    if (s->count < SYNC_WINDOW)
        s->count++;
    refit(s, x, y);
    return error;
}
