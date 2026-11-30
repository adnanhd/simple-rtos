#include "model.h"

static const float sine20[20] = {
     0.0f,         0.30901699f,  0.58778525f,  0.80901699f,  0.95105652f,
     1.0f,         0.95105652f,  0.80901699f,  0.58778525f,  0.30901699f,
     0.0f,        -0.30901699f, -0.58778525f, -0.80901699f, -0.95105652f,
    -1.0f,        -0.95105652f, -0.80901699f, -0.58778525f, -0.30901699f,
};

static float uniform(uint32_t *rng) {
    *rng ^= *rng << 13;
    *rng ^= *rng >> 17;
    *rng ^= *rng << 5;
    return (float)(*rng >> 8) * (1.0f / 16777216.0f);
}

/* Sum of four uniforms, scaled to unit variance */
static float gauss(uint32_t *rng) {
    float sum = uniform(rng) + uniform(rng) + uniform(rng) + uniform(rng);
    return (sum - 2.0f) * 1.7320508f;
}

void sensor_init(struct sensor *s, uint8_t node) {
    s->rng = 0x12345678u ^ (node + 1u) * 0x9E3779B9u;
    s->k = 0;
    s->fault = false;
    int kind = node % 5;
    s->amp = 0.8f + 0.1f * kind;
    s->noise = 0.10f + 0.05f * kind;
    s->hf = 0.6f - 0.1f * kind;
}

float sensor_read(struct sensor *s) {
    float u = uniform(&s->rng);
    if (s->fault ? u < 1.0f / 100 : u < 1.0f / 300)
        s->fault = !s->fault;
    float x = s->amp * sine20[s->k % 20] + s->noise * gauss(&s->rng);
    if (s->fault)
        x = 1.5f * x + ((s->k & 1) ? s->hf : -s->hf);
    s->window[s->k % WINDOW] = x;
    s->k++;
    return x;
}

/* Mean |x|, variance, zero-crossing rate and half the peak-to-peak range
 * of the window, oldest sample first, shifted to sit near zero */
void features(const struct sensor *s, float x[NFEAT]) {
    float sum_abs = 0, sum = 0, sum_sq = 0, lo = 1e9f, hi = -1e9f, prev = 0;
    int crossings = 0;
    for (int i = 0; i < WINDOW; i++) {
        float v = s->window[(s->k + i) % WINDOW];
        sum_abs += v < 0 ? -v : v;
        sum += v;
        sum_sq += v * v;
        lo = v < lo ? v : lo;
        hi = v > hi ? v : hi;
        crossings += i > 0 && (v < 0) != (prev < 0);
        prev = v;
    }
    float mean = sum / WINDOW;
    x[0] = sum_abs / WINDOW - 0.6f;
    x[1] = sum_sq / WINDOW - mean * mean - 0.4f;
    x[2] = (float)crossings / WINDOW * 4.0f - 0.5f;
    x[3] = (hi - lo) * 0.5f - 1.0f;
}

/* e^x by 2^k * e^r with |r| <= ln2 / 2 and a degree-5 polynomial */
static float exp_approx(float x) {
    x = x > 20.0f ? 20.0f : x < -20.0f ? -20.0f : x;
    float kf = x * 1.44269504f;
    int k = (int)(kf + (kf >= 0 ? 0.5f : -0.5f));
    float r = x - (float)k * 0.69314718f;
    float p = 1 + r * (1 + r * (0.5f + r * (1.0f / 6 + r * (1.0f / 24 + r * (1.0f / 120)))));
    union { uint32_t u; float f; } scale = { .u = (uint32_t)(k + 127) << 23 };
    return p * scale.f;
}

float sigmoid(float z) {
    return 1.0f / (1.0f + exp_approx(-z));
}

float predict(const float w[NWEIGHT], const float x[NFEAT]) {
    float z = w[NFEAT];
    for (int j = 0; j < NFEAT; j++)
        z += w[j] * x[j];
    return sigmoid(z);
}

void evaluate(const float w[NWEIGHT], const struct sample *data, uint16_t n,
              float *brier_sum, uint16_t *correct) {
    *brier_sum = 0;
    *correct = 0;
    for (uint16_t i = 0; i < n; i++) {
        float p = predict(w, data[i].x);
        float e = p - data[i].y;
        *brier_sum += e * e;
        *correct += (p > 0.5f) == (data[i].y != 0);
    }
}

void train_local(const float w[NWEIGHT], const struct sample *data, uint16_t n,
                 uint8_t epochs, float lr, float dw[NWEIGHT]) {
    float v[NWEIGHT];
    for (int j = 0; j < NWEIGHT; j++)
        v[j] = w[j];
    for (uint8_t e = 0; e < epochs; e++) {
        for (uint16_t i = 0; i < n; i++) {
            float g = lr * (predict(v, data[i].x) - data[i].y);
            for (int j = 0; j < NFEAT; j++)
                v[j] -= g * data[i].x[j];
            v[NFEAT] -= g;
        }
    }
    for (int j = 0; j < NWEIGHT; j++)
        dw[j] = v[j] - w[j];
}
