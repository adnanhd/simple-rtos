#ifndef CLUSTER_PROTO_H
#define CLUSTER_PROTO_H

/* Cluster messages over net.h; tools/cluster.py reads the same format */
#include "net.h"

#define NODE_ROUTER         0xFE
#define NODE_ALL            NET_BROADCAST

#define MSG_HELLO    'H'    /* node -> router: link is up, send ASSIGN */
#define MSG_ASSIGN   'A'    /* router -> node: u8 id, u8 count, i32 ppm, i64 offset_us
                               (the node's simulated crystal error) */
#define MSG_START    'B'    /* router -> all: begin */
#define MSG_PING     'P'    /* node -> node 0: u16 seq, i64 t1 */
#define MSG_PONG     'Q'    /* node 0 -> node: u16 seq, i64 t1, i64 t2, i64 t3 */
#define MSG_WEIGHTS  'W'    /* node 0 -> all: u16 round, u8 train, f32 w[5] */
#define MSG_UPDATE   'U'    /* node -> node 0: u16 round, f32 dw[5],
                               u16 samples, f32 brier_sum, u16 correct */
#define MSG_ROUND    'R'    /* node 0 -> router: u16 round, f32 brier,
                               f32 accuracy, u8 nodes */
#define MSG_STATS    'S'    /* node -> router, each second: u32 jobs,
                               u32 misses, u32 max_jitter_us, u32 max_response_us,
                               u32 correct, u32 total, u32 train_us, u32 round,
                               u32 exchanges, u32 max_error_us, u32 max_half_rtt_us,
                               u64 raw_us, i64 synced_us */

/* Byte offsets of the fields stamped at the moment of sending */
#define PING_T1      2
#define PONG_T3      18
#define STATS_RAW    44
#define STATS_SYNCED 52

#endif /* CLUSTER_PROTO_H */
