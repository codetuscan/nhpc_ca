#ifndef PERF_MODEL_H
#define PERF_MODEL_H

#include "ca_optimizer.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Performance model parameters derived from Equations 2-4 of the paper.
 *
 * latency          (alpha): Fixed cost per MPI message (seconds).
 * bandwidth        (beta):  Sustainable bandwidth in bytes per second.
 * bytes_per_node:  Payload size associated with a communicated node (bytes).
 * compute_per_node (gamma): Additional compute cost per redundant halo node (seconds).
 */
typedef struct {
    double latency;           // Seconds per message
    double bandwidth;         // Bytes per second
    double bytes_per_node;    // Bytes transferred for each node-level datum
    double compute_per_node;  // Seconds of work per redundant halo node
} PerfModelParams;

typedef struct {
    double baseline_comm_time;    // alpha * msgs + payload/bandwidth
    double ca_comm_time;          // CA communication time
    double ca_compute_time;       // gamma * redundant work
    double baseline_total_time;   // Comm-only baseline (for comparison)
    double ca_total_time;         // CA comm + redundant compute
    double predicted_speedup;     // baseline_total / ca_total
    double predicted_reduction;   // 1 - ca_total / baseline_total
} PerfModelResult;

PerfModelParams perf_model_default_params(void);

PerfModelResult perf_model_partition(const CAPartitionMetrics *metrics,
                                     const PerfModelParams *params);
PerfModelResult perf_model_chain(const CAChainMetrics *metrics,
                                 const PerfModelParams *params);

void perf_model_print_partition(const CAPartitionMetrics *metrics,
                                const PerfModelResult *result,
                                const PerfModelParams *params);
void perf_model_print_chain(const CAChainMetrics *metrics,
                            const PerfModelResult *result,
                            const PerfModelParams *params);

#ifdef __cplusplus
}
#endif

#endif // PERF_MODEL_H
