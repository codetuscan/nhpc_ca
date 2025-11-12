#include "perf_model.h"

#include <stdio.h>
#include <string.h>

PerfModelParams perf_model_default_params(void) {
    PerfModelParams params;
    params.latency = 3.0e-6;          // 3 microseconds per message
    params.bandwidth = 12.0e9;        // 12 GB/s effective bandwidth
    params.bytes_per_node = 64.0;     // Assume 64 bytes of payload per node update
    params.compute_per_node = 5.0e-9;  // 5 ns of redundant compute per extra node
    return params;
}

static PerfModelResult perf_model_internal(long standard_messages,
                                           long ca_messages,
                                           long standard_volume,
                                           long ca_volume,
                                           long redundant_nodes,
                                           const PerfModelParams *params) {
    PerfModelResult result;
    memset(&result, 0, sizeof(result));
    if (!params) {
        return result;
    }

    if (standard_messages <= 0 || standard_volume < 0 || ca_messages < 0 ||
        ca_volume < 0 || redundant_nodes < 0) {
        return result;
    }

    double baseline_payload = (double)standard_volume * params->bytes_per_node;
    double ca_payload = (double)ca_volume * params->bytes_per_node;

    result.baseline_comm_time =
        (double)standard_messages * params->latency +
        (params->bandwidth > 0.0 ? baseline_payload / params->bandwidth : 0.0);

    result.ca_comm_time =
        (double)ca_messages * params->latency +
        (params->bandwidth > 0.0 ? ca_payload / params->bandwidth : 0.0);

    result.ca_compute_time = (double)redundant_nodes * params->compute_per_node;

    result.baseline_total_time = result.baseline_comm_time;
    result.ca_total_time = result.ca_comm_time + result.ca_compute_time;

    if (result.ca_total_time > 0.0) {
        result.predicted_speedup =
            result.baseline_total_time / result.ca_total_time;
    }
    if (result.baseline_total_time > 0.0) {
        result.predicted_reduction =
            1.0 - (result.ca_total_time / result.baseline_total_time);
    }

    return result;
}

PerfModelResult perf_model_partition(const CAPartitionMetrics *metrics,
                                     const PerfModelParams *params) {
    if (!metrics || !params) {
        PerfModelResult empty;
        memset(&empty, 0, sizeof(empty));
        return empty;
    }
    return perf_model_internal(metrics->standard_messages,
                               metrics->ca_messages,
                               metrics->standard_volume,
                               metrics->ca_volume,
                               metrics->redundant_compute_nodes,
                               params);
}

PerfModelResult perf_model_chain(const CAChainMetrics *metrics,
                                 const PerfModelParams *params) {
    if (!metrics || !params) {
        PerfModelResult empty;
        memset(&empty, 0, sizeof(empty));
        return empty;
    }
    return perf_model_internal(metrics->standard_messages,
                               metrics->ca_messages,
                               metrics->standard_volume,
                               metrics->ca_volume,
                               metrics->redundant_compute_nodes,
                               params);
}

void perf_model_print_partition(const CAPartitionMetrics *metrics,
                                const PerfModelResult *result,
                                const PerfModelParams *params) {
    if (!metrics || !result || !params) {
        return;
    }

    printf("  [Model] Baseline comm time: %.6e s\n", result->baseline_comm_time);
    printf("  [Model] CA comm time: %.6e s\n", result->ca_comm_time);
    if (metrics->redundant_compute_nodes > 0) {
        printf("  [Model] CA redundant compute: %.6e s (%ld nodes)\n",
               result->ca_compute_time,
               metrics->redundant_compute_nodes);
    }
    printf("  [Model] CA total time: %.6e s\n", result->ca_total_time);
    if (result->predicted_speedup > 0.0) {
        printf("  [Model] Predicted speedup: %.3fx (%.1f%% reduction)\n",
               result->predicted_speedup,
               result->predicted_reduction * 100.0);
    }
}

void perf_model_print_chain(const CAChainMetrics *metrics,
                            const PerfModelResult *result,
                            const PerfModelParams *params) {
    if (!metrics || !result || !params) {
        return;
    }

    printf("\n=== Performance Model Summary ===\n");
    printf("Latency (alpha): %.3e s, Bandwidth: %.3e B/s\n",
           params->latency, params->bandwidth);
    printf("Payload per node: %.1f B, Compute per node: %.3e s\n",
           params->bytes_per_node, params->compute_per_node);
    printf("Baseline comm time: %.6e s\n", result->baseline_comm_time);
    printf("CA comm time: %.6e s\n", result->ca_comm_time);
    printf("CA redundant compute: %.6e s (%ld nodes)\n",
           result->ca_compute_time, metrics->redundant_compute_nodes);
    printf("CA total time: %.6e s\n", result->ca_total_time);
    if (result->predicted_speedup > 0.0) {
        printf("Predicted speedup: %.3fx (%.1f%% reduction)\n",
               result->predicted_speedup,
               result->predicted_reduction * 100.0);
    }
}
