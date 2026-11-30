#ifndef CLUSTER_MODEL_H
#define CLUSTER_MODEL_H

#include "types.h"

/* Simulated vibration sensor: a 5 Hz sine sampled at 100 Hz plus noise.
 * A fault (a two-state Markov chain, about a quarter of the time) raises
 * the amplitude and adds a high-frequency component. Each node gets its
 * own amplitude, noise and fault strength (five kinds, by node % 5), so
 * the nodes' data differ. */
#define WINDOW 32

struct sensor {
    uint32_t rng;
    uint32_t k;             /* samples taken */
    bool fault;             /* ground truth for the newest sample */
    float amp, noise, hf;
    float window[WINDOW];
};

void sensor_init(struct sensor *s, uint8_t node);
float sensor_read(struct sensor *s);

/* Logistic regression on four window features plus a bias */
#define NFEAT 4
#define NWEIGHT (NFEAT + 1)

struct sample {
    float x[NFEAT];
    uint8_t y;
};

void features(const struct sensor *s, float x[NFEAT]);
float sigmoid(float z);
float predict(const float w[NWEIGHT], const float x[NFEAT]);

/* Brier score sum and correct decisions of w over samples */
void evaluate(const float w[NWEIGHT], const struct sample *data, uint16_t n,
              float *brier_sum, uint16_t *correct);

/* Federated averaging, local part: run epochs of SGD from w and write the
 * change of the weights into dw */
void train_local(const float w[NWEIGHT], const struct sample *data, uint16_t n,
                 uint8_t epochs, float lr, float dw[NWEIGHT]);

#endif /* CLUSTER_MODEL_H */
