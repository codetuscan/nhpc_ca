#ifndef CA_OPTIMIZER_H
#define CA_OPTIMIZER_H

#include "mesh.h"
#include "partition.h"
#include "halo.h"
#include "loop_chain.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int partition_rank;
    int num_neighbors;
    int num_loops;
    int required_depth;

    long standard_messages;   // Baseline: loop-by-loop single-layer halo
    long ca_messages;         // CA: aggregated multi-layer exchange
    long standard_volume;     // Approximate element count communicated (send side)
    long ca_volume;           // Approximate element count for CA
    long standard_recv_nodes; // Unique ghost nodes for baseline halo
    long ca_recv_nodes;       // Unique ghost nodes for CA multi-layer halo
    long redundant_compute_nodes; // Additional nodes computed locally in CA

    double message_reduction; // (standard - ca)/standard
    double volume_reduction;  // (standard - ca)/standard
    double redundant_compute_ratio; // redundant / baseline

    double simulated_baseline_time; // Synthetic timer for baseline exchange
    double simulated_ca_time;       // Synthetic timer for CA exchange
} CAPartitionMetrics;

typedef struct {
    int num_partitions;
    int num_loops;
    int required_depth;

    long standard_messages;
    long ca_messages;
    long standard_volume;
    long ca_volume;
    long standard_recv_nodes;
    long ca_recv_nodes;
    long redundant_compute_nodes;

    double message_reduction;
    double volume_reduction;
    double redundant_compute_ratio;
    double simulated_baseline_time;
    double simulated_ca_time;
} CAChainMetrics;

int ca_compute_partition_metrics(const Mesh *mesh,
                                 const Partition *part,
                                 const Halo *standard_halo,
                                 const MultiLayerHalo *multi_halo,
                                 const LCChainAnalysis *analysis,
                                 CAPartitionMetrics *out);

CAChainMetrics ca_aggregate_metrics(const CAPartitionMetrics *metrics, int count);

void ca_print_partition_metrics(const CAPartitionMetrics *metrics);
void ca_print_chain_metrics(const CAChainMetrics *metrics);

#ifdef __cplusplus
}
#endif

#endif // CA_OPTIMIZER_H
