#include "ca_optimizer.h"
#include <stdio.h>
#include <string.h>

static long sum_multi_volume(const MultiLayerHalo *multi) {
    if (!multi) return 0;
    long total = 0;
    for (int d = 0; d < multi->num_layers; d++) {
        if (!multi->layer_neighbor_counts[d]) continue;
        for (int n = 0; n < multi->num_neighbors; n++) {
            total += multi->layer_neighbor_counts[d][n];
        }
    }
    return total;
}

int ca_compute_partition_metrics(const Mesh *mesh,
                                 const Partition *part,
                                 const Halo *standard_halo,
                                 const MultiLayerHalo *multi_halo,
                                 const LCChainAnalysis *analysis,
                                 CAPartitionMetrics *out) {
    (void)mesh;

    if (!part || !analysis || !out) {
        return -1;
    }
    memset(out, 0, sizeof(*out));

    out->partition_rank = part->rank;
    out->num_neighbors = part->num_neighbors;
    out->num_loops = analysis->num_loops;
    out->required_depth = analysis->required_halo_depth;

    long standard_messages = 0;
    long standard_volume = 0;

    if (analysis->num_loops > 0 && part->num_neighbors > 0) {
        standard_messages = (long)analysis->num_loops * (long)part->num_neighbors;
    }
    if (analysis->num_loops > 0 && standard_halo) {
        standard_volume = (long)analysis->num_loops * (long)standard_halo->total_send_nodes;
    }

    long ca_messages = part->num_neighbors; // One aggregated exchange per neighbor
    long ca_volume = sum_multi_volume(multi_halo);

    out->standard_messages = standard_messages;
    out->standard_volume = standard_volume;
    out->ca_messages = ca_messages;
    out->ca_volume = ca_volume;

    long standard_recv = standard_halo ? (long)standard_halo->total_recv_nodes : 0;
    long ca_recv = multi_halo ? (long)multi_halo->total_recv_nodes : standard_recv;
    if (ca_recv < standard_recv) {
        ca_recv = standard_recv;
    }
    long redundant = ca_recv - standard_recv;
    if (redundant < 0) {
        redundant = 0;
    }

    out->standard_recv_nodes = standard_recv;
    out->ca_recv_nodes = ca_recv;
    out->redundant_compute_nodes = redundant;

    if (standard_messages > 0) {
        out->message_reduction =
            (double)(standard_messages - ca_messages) / (double)standard_messages;
    }
    if (standard_volume > 0) {
        out->volume_reduction =
            (double)(standard_volume - ca_volume) / (double)standard_volume;
    }
    if (standard_recv > 0 && redundant > 0) {
        out->redundant_compute_ratio = (double)redundant / (double)standard_recv;
    }

    return 0;
}

CAChainMetrics ca_aggregate_metrics(const CAPartitionMetrics *metrics, int count) {
    CAChainMetrics agg;
    memset(&agg, 0, sizeof(agg));
    if (!metrics || count <= 0) {
        return agg;
    }

    agg.num_partitions = count;
    agg.num_loops = metrics[0].num_loops;
    agg.required_depth = metrics[0].required_depth;

    long std_msgs = 0;
    long ca_msgs = 0;
    long std_vol = 0;
    long ca_vol = 0;
    long std_recv = 0;
    long ca_recv = 0;
    long redundant_total = 0;
    double sim_base = 0.0;
    double sim_ca = 0.0;

    for (int i = 0; i < count; i++) {
        std_msgs += metrics[i].standard_messages;
        ca_msgs += metrics[i].ca_messages;
        std_vol += metrics[i].standard_volume;
        ca_vol += metrics[i].ca_volume;
        std_recv += metrics[i].standard_recv_nodes;
        ca_recv += metrics[i].ca_recv_nodes;
        redundant_total += metrics[i].redundant_compute_nodes;
        sim_base += metrics[i].simulated_baseline_time;
        sim_ca += metrics[i].simulated_ca_time;
    }

    agg.standard_messages = std_msgs;
    agg.ca_messages = ca_msgs;
    agg.standard_volume = std_vol;
    agg.ca_volume = ca_vol;
    agg.standard_recv_nodes = std_recv;
    agg.ca_recv_nodes = ca_recv;
    agg.redundant_compute_nodes = redundant_total;
    agg.simulated_baseline_time = sim_base;
    agg.simulated_ca_time = sim_ca;

    if (std_msgs > 0) {
        agg.message_reduction = (double)(std_msgs - ca_msgs) / (double)std_msgs;
    }
    if (std_vol > 0) {
        agg.volume_reduction = (double)(std_vol - ca_vol) / (double)std_vol;
    }
    if (std_recv > 0 && redundant_total > 0) {
        agg.redundant_compute_ratio = (double)redundant_total / (double)std_recv;
    }

    return agg;
}

void ca_print_partition_metrics(const CAPartitionMetrics *m) {
    if (!m) return;

    printf("Partition %d:\n", m->partition_rank);
    printf("  Neighbors: %d\n", m->num_neighbors);
    printf("  Loops in chain: %d\n", m->num_loops);
    printf("  Required halo depth: %d\n", m->required_depth);
    printf("  Standard messages: %ld\n", m->standard_messages);
    printf("  CA messages: %ld\n", m->ca_messages);
    printf("  Standard volume (nodes): %ld\n", m->standard_volume);
    printf("  CA volume (nodes): %ld\n", m->ca_volume);
    printf("  Baseline halo recv nodes: %ld\n", m->standard_recv_nodes);
    printf("  CA halo recv nodes: %ld\n", m->ca_recv_nodes);
    printf("  Redundant compute nodes: %ld (%.1f%% over baseline)\n",
           m->redundant_compute_nodes,
           m->redundant_compute_ratio * 100.0);
    printf("  Message reduction: %.1f%%\n", m->message_reduction * 100.0);
    printf("  Volume reduction: %.1f%%\n", m->volume_reduction * 100.0);
    if (m->simulated_baseline_time > 0.0 || m->simulated_ca_time > 0.0) {
        printf("  Simulated baseline exchange: %.6f s\n", m->simulated_baseline_time);
        printf("  Simulated CA exchange: %.6f s\n", m->simulated_ca_time);
    }
}

void ca_print_chain_metrics(const CAChainMetrics *m) {
    if (!m) return;

    printf("\n=== Chain Communication Summary ===\n");
    printf("Partitions considered: %d\n", m->num_partitions);
    printf("Loops per chain: %d\n", m->num_loops);
    printf("Required halo depth: %d\n", m->required_depth);
    printf("Standard messages: %ld\n", m->standard_messages);
    printf("CA messages: %ld\n", m->ca_messages);
    printf("Standard volume (nodes): %ld\n", m->standard_volume);
    printf("CA volume (nodes): %ld\n", m->ca_volume);
    printf("Baseline halo recv nodes: %ld\n", m->standard_recv_nodes);
    printf("CA halo recv nodes: %ld\n", m->ca_recv_nodes);
    printf("Redundant compute nodes: %ld (%.1f%% over baseline)\n",
           m->redundant_compute_nodes,
           m->redundant_compute_ratio * 100.0);
    printf("Message reduction: %.1f%%\n", m->message_reduction * 100.0);
    printf("Volume reduction: %.1f%%\n", m->volume_reduction * 100.0);
    if (m->simulated_baseline_time > 0.0 || m->simulated_ca_time > 0.0) {
        printf("Simulated baseline comm time: %.6f s\n", m->simulated_baseline_time);
        printf("Simulated CA comm time: %.6f s\n", m->simulated_ca_time);
    }
}
