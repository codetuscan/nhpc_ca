#define _POSIX_C_SOURCE 199309L

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "mesh.h"
#include "mesh_loader.h"
#include "partition.h"
#include "halo.h"
#include "loop_chain.h"
#include "ca_optimizer.h"
#include "perf_model.h"

static volatile double comm_sink = 0.0;

static double wall_time(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static double simulate_baseline_exchange(const Halo *standard,
                                         const LCChainAnalysis *analysis) {
    if (!standard || !analysis) {
        return 0.0;
    }
    int loops = analysis->num_loops > 0 ? analysis->num_loops : 1;
    if (standard->num_neighbors <= 0 || loops <= 0) {
        return 0.0;
    }

    double start = wall_time();
    for (int l = 0; l < loops; l++) {
        for (int n = 0; n < standard->num_neighbors; n++) {
            int count = standard->send_counts ? standard->send_counts[n] : 0;
            for (int c = 0; c < count; c++) {
                comm_sink += (double)(l + n + c);
            }
        }
    }
    double end = wall_time();
    double guard = comm_sink;
    (void)guard;
    return end - start;
}

static double simulate_ca_exchange(const MultiLayerHalo *multi) {
    if (!multi) {
        return 0.0;
    }
    if (multi->num_neighbors <= 0 || multi->num_layers <= 0) {
        return 0.0;
    }

    double start = wall_time();
    for (int n = 0; n < multi->num_neighbors; n++) {
        for (int d = 0; d < multi->num_layers; d++) {
            int count = 0;
            if (multi->layer_neighbor_counts && multi->layer_neighbor_counts[d]) {
                count = multi->layer_neighbor_counts[d][n];
            }
            for (int c = 0; c < count; c++) {
                comm_sink += (double)(n + d + c);
            }
        }
    }
    double end = wall_time();
    double guard = comm_sink;
    (void)guard;
    return end - start;
}

static Mesh* create_test_mesh(int size) {
    int num_nodes = (size + 1) * (size + 1);
    int num_edges = 2 * size * (size + 1);
    int num_cells = size * size;

    printf("Creating test mesh: %dx%d grid\n", size, size);
    Mesh *mesh = mesh_create(num_nodes, num_edges, num_cells);
    if (!mesh) return NULL;

    int node_id = 0;
    for (int j = 0; j <= size; j++) {
        for (int i = 0; i <= size; i++) {
            mesh->nodes[node_id].id = node_id;
            mesh->nodes[node_id].coords[0] = (double)i;
            mesh->nodes[node_id].coords[1] = (double)j;
            mesh->nodes[node_id].coords[2] = 0.0;
            node_id++;
        }
    }

    int edge_id = 0;
    for (int j = 0; j <= size; j++) {
        for (int i = 0; i < size; i++) {
            mesh->edges[edge_id].id = edge_id;
            mesh->edges[edge_id].nodes[0] = j * (size + 1) + i;
            mesh->edges[edge_id].nodes[1] = j * (size + 1) + i + 1;
            edge_id++;
        }
    }
    for (int j = 0; j < size; j++) {
        for (int i = 0; i <= size; i++) {
            mesh->edges[edge_id].id = edge_id;
            mesh->edges[edge_id].nodes[0] = j * (size + 1) + i;
            mesh->edges[edge_id].nodes[1] = (j + 1) * (size + 1) + i;
            edge_id++;
        }
    }

    for (int j = 0; j < size; j++) {
        for (int i = 0; i < size; i++) {
            int cell_id = j * size + i;
            mesh->cells[cell_id].id = cell_id;
            mesh->cells[cell_id].num_nodes = 4;
            mesh->cells[cell_id].nodes = (int*)malloc(4 * sizeof(int));
            mesh->cells[cell_id].nodes[0] = j * (size + 1) + i;
            mesh->cells[cell_id].nodes[1] = j * (size + 1) + i + 1;
            mesh->cells[cell_id].nodes[2] = (j + 1) * (size + 1) + i + 1;
            mesh->cells[cell_id].nodes[3] = (j + 1) * (size + 1) + i;
            mesh->cells[cell_id].num_edges = 0;
            mesh->cells[cell_id].edges = NULL;
        }
    }

    mesh_build_connectivity(mesh);
    mesh_calculate_bounds(mesh);
    return mesh;
}

static LCLoopChain* build_example_chain(LCChainAnalysis *analysis_out) {
    LCDataset q = { .name = "q", .located_on = LC_SET_NODES };
    LCDataset res = { .name = "res", .located_on = LC_SET_EDGES };

    LCLoopChain *chain = loop_chain_create(4);
    if (!chain) return NULL;

    loop_chain_init_loop(chain, 0, "update_kernel", LC_SET_EDGES, 2);
    loop_chain_set_access(chain, 0, 0, &q, LC_ACCESS_RW, 1, "edge updates nodal flow");
    loop_chain_set_access(chain, 0, 1, &res, LC_ACCESS_WRITE, 0, "writes edge residual");

    loop_chain_init_loop(chain, 1, "regflug", LC_SET_NODES, 1);
    loop_chain_set_access(chain, 1, 0, &q, LC_ACCESS_READ, 0, "reads updated flow");

    loop_chain_init_loop(chain, 2, "ilsav", LC_SET_EDGES, 2);
    loop_chain_set_access(chain, 2, 0, &res, LC_ACCESS_READ, 0, "reads residual");
    loop_chain_set_access(chain, 2, 1, &q, LC_ACCESS_READ, 1, "edge needs neighbor q");

    loop_chain_init_loop(chain, 3, "periodicity", LC_SET_NODES, 1);
    loop_chain_set_access(chain, 3, 0, &q, LC_ACCESS_WRITE, 0, "renormalise nodal q");

    if (analysis_out) {
        *analysis_out = loop_chain_analyze(chain);
        if (analysis_out->required_halo_depth < 1) {
            analysis_out->required_halo_depth = 1;
        }
    }

    return chain;
}

static void csv_write_header(FILE *fp) {
    fprintf(fp,
            "mesh,mesh_nodes,mesh_edges,partitions,partition_rank,type,"
            "latency_s,bandwidth_Bs,payload_bytes,compute_s_per_node,"
            "loops,required_depth,standard_messages,ca_messages,"
            "standard_volume,ca_volume,standard_recv_nodes,ca_recv_nodes,"
            "redundant_nodes,message_reduction,volume_reduction,"
            "sim_baseline_s,sim_ca_s,model_baseline_comm_s,"
            "model_ca_comm_s,model_redundant_compute_s,model_total_s,"
            "predicted_speedup\n");
}

static void csv_write_partition(FILE *fp,
                                const char *mesh_label,
                                const Mesh *mesh,
                                int num_partitions,
                                const PerfModelParams *params,
                                const CAPartitionMetrics *metrics,
                                const PerfModelResult *model) {
    if (!fp || !mesh_label || !mesh || !params || !metrics || !model) {
        return;
    }
    fprintf(fp, "%s,%d,%d,%d,%d,partition,",
        mesh_label,
        mesh->num_nodes,
        mesh->num_edges,
        num_partitions,
        metrics->partition_rank);
    fprintf(fp, "%.9e,%.9e,%.9f,%.9e,",
        params->latency,
        params->bandwidth,
        params->bytes_per_node,
        params->compute_per_node);
    fprintf(fp, "%d,%d,%ld,%ld,%ld,%ld,%ld,%ld,%ld,",
        metrics->num_loops,
        metrics->required_depth,
        metrics->standard_messages,
        metrics->ca_messages,
        metrics->standard_volume,
        metrics->ca_volume,
        metrics->standard_recv_nodes,
        metrics->ca_recv_nodes,
        metrics->redundant_compute_nodes);
    fprintf(fp, "%.9f,%.9f,%.9e,%.9e,%.9e,%.9e,%.9e,%.9e,%.9f\n",
        metrics->message_reduction,
        metrics->volume_reduction,
        metrics->simulated_baseline_time,
        metrics->simulated_ca_time,
        model->baseline_comm_time,
        model->ca_comm_time,
        model->ca_compute_time,
        model->ca_total_time,
        model->predicted_speedup);
}

static void csv_write_chain(FILE *fp,
                            const char *mesh_label,
                            const Mesh *mesh,
                            int num_partitions,
                            const PerfModelParams *params,
                            const CAChainMetrics *metrics,
                            const PerfModelResult *model) {
    if (!fp || !mesh_label || !mesh || !params || !metrics || !model) {
        return;
    }
    fprintf(fp, "%s,%d,%d,%d,%d,chain,",
        mesh_label,
        mesh->num_nodes,
        mesh->num_edges,
        num_partitions,
        -1);
    fprintf(fp, "%.9e,%.9e,%.9f,%.9e,",
        params->latency,
        params->bandwidth,
        params->bytes_per_node,
        params->compute_per_node);
    fprintf(fp, "%d,%d,%ld,%ld,%ld,%ld,%ld,%ld,%ld,",
        metrics->num_loops,
        metrics->required_depth,
        metrics->standard_messages,
        metrics->ca_messages,
        metrics->standard_volume,
        metrics->ca_volume,
        metrics->standard_recv_nodes,
        metrics->ca_recv_nodes,
        metrics->redundant_compute_nodes);
    fprintf(fp, "%.9f,%.9f,%.9e,%.9e,%.9e,%.9e,%.9e,%.9e,%.9f\n",
        metrics->message_reduction,
        metrics->volume_reduction,
        metrics->simulated_baseline_time,
        metrics->simulated_ca_time,
        model->baseline_comm_time,
        model->ca_comm_time,
        model->ca_compute_time,
        model->ca_total_time,
        model->predicted_speedup);
}

int main(int argc, char **argv) {
    printf("=================================================\n");
    printf("  MPI_OP2 Communication-Avoiding Demo\n");
    printf("  Phase 5: CA Optimizer Metrics\n");
    printf("=================================================\n\n");

    int num_partitions = 4;
    int grid_size = 20;
    int use_test_mesh = 1;
    const char *csv_path = NULL;

    PerfModelParams params = perf_model_default_params();
    double latency_override_us = -1.0;
    double bandwidth_override_gbps = -1.0;
    double compute_override_ns = -1.0;

    int have_grid = 0;
    int have_parts = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--real") == 0) {
            use_test_mesh = 0;
        } else if (strcmp(argv[i], "--latency") == 0 && i + 1 < argc) {
            latency_override_us = atof(argv[++i]);
        } else if (strcmp(argv[i], "--bandwidth") == 0 && i + 1 < argc) {
            bandwidth_override_gbps = atof(argv[++i]);
        } else if (strcmp(argv[i], "--compute") == 0 && i + 1 < argc) {
            compute_override_ns = atof(argv[++i]);
        } else if (strcmp(argv[i], "--bytes") == 0 && i + 1 < argc) {
            params.bytes_per_node = atof(argv[++i]);
        } else if (strcmp(argv[i], "--csv") == 0 && i + 1 < argc) {
            csv_path = argv[++i];
        } else if (!have_grid) {
            grid_size = atoi(argv[i]);
            have_grid = 1;
        } else if (!have_parts) {
            num_partitions = atoi(argv[i]);
            have_parts = 1;
        }
    }

    if (grid_size < 4) grid_size = 4;
    if (grid_size > 200) grid_size = 200;
    if (num_partitions < 1) num_partitions = 1;
    if (num_partitions > 64) num_partitions = 64;

    if (latency_override_us > 0.0) {
        params.latency = latency_override_us * 1.0e-6;
    }
    if (bandwidth_override_gbps > 0.0) {
        params.bandwidth = bandwidth_override_gbps * 1.0e9;
    }
    if (compute_override_ns > 0.0) {
        params.compute_per_node = compute_override_ns * 1.0e-9;
    }

    printf("Partitions: %d\n", num_partitions);
    printf("Performance model parameters: latency %.3e s, bandwidth %.3e B/s, payload %.1f B, compute %.3e s/node\n\n",
           params.latency, params.bandwidth, params.bytes_per_node, params.compute_per_node);

    FILE *csv_fp = NULL;
    bool csv_needs_header = true;
    if (csv_path) {
        FILE *probe = fopen(csv_path, "r");
        if (probe) {
            csv_needs_header = false;
            fclose(probe);
        }
        csv_fp = fopen(csv_path, "a");
        if (!csv_fp) {
            fprintf(stderr, "Warning: unable to open CSV file '%s': %s\n", csv_path, strerror(errno));
        } else if (csv_needs_header) {
            csv_write_header(csv_fp);
        }
    }

    LCChainAnalysis analysis;
    memset(&analysis, 0, sizeof(analysis));
    LCLoopChain *chain = build_example_chain(&analysis);
    if (!chain) {
        fprintf(stderr, "Failed to build loop chain\n");
        return 1;
    }

    printf("Loop chain requires halo depth %d across %d loops\n\n",
           analysis.required_halo_depth, analysis.num_loops);

    Mesh *mesh = NULL;
    if (use_test_mesh) {
        mesh = create_test_mesh(grid_size);
    } else {
        printf("Loading real mesh: data/m6wing.h5\n");
        mesh = load_mesh_hdf5("data/m6wing.h5");
    }
    if (!mesh) {
        fprintf(stderr, "Failed to load mesh\n");
        loop_chain_destroy(chain);
        loop_chain_analysis_destroy(&analysis);
        return 1;
    }

    Partition *partitions = NULL;
    if (partition_mesh_metis(mesh, num_partitions, &partitions) != 0 || !partitions) {
        fprintf(stderr, "Failed to partition mesh\n");
        mesh_destroy(mesh);
        loop_chain_destroy(chain);
        loop_chain_analysis_destroy(&analysis);
        return 1;
    }

    CAPartitionMetrics *part_metrics = (CAPartitionMetrics*)calloc(num_partitions, sizeof(CAPartitionMetrics));
    if (!part_metrics) {
        fprintf(stderr, "Failed to allocate metrics array\n");
        partitions_destroy(partitions, num_partitions);
        mesh_destroy(mesh);
        loop_chain_destroy(chain);
        loop_chain_analysis_destroy(&analysis);
        return 1;
    }

    char mesh_label[64];
    if (use_test_mesh) {
        snprintf(mesh_label, sizeof(mesh_label), "grid-%dx%d", grid_size, grid_size);
    } else {
        snprintf(mesh_label, sizeof(mesh_label), "m6wing");
    }

    printf("=== Per-partition communication comparison ===\n");
    for (int i = 0; i < num_partitions; i++) {
        Halo *standard = halo_build_single_layer(mesh, &partitions[i]);
        MultiLayerHalo *multi = halo_build_multi_layer(mesh, partitions, num_partitions,
                                                       i, analysis.required_halo_depth);
        if (!standard || !multi) {
            fprintf(stderr, "Partition %d: failed to build halo structures\n", i);
            halo_destroy(standard);
            multihalo_destroy(multi);
            continue;
        }

        if (ca_compute_partition_metrics(mesh, &partitions[i], standard, multi,
                                          &analysis, &part_metrics[i]) == 0) {
            double baseline_sim = simulate_baseline_exchange(standard, &analysis);
            double ca_sim = simulate_ca_exchange(multi);
            part_metrics[i].simulated_baseline_time = baseline_sim;
            part_metrics[i].simulated_ca_time = ca_sim;
            ca_print_partition_metrics(&part_metrics[i]);
            PerfModelResult per_model = perf_model_partition(&part_metrics[i], &params);
            perf_model_print_partition(&part_metrics[i], &per_model, &params);
            if (csv_fp) {
                csv_write_partition(csv_fp, mesh_label, mesh, num_partitions, &params,
                                    &part_metrics[i], &per_model);
            }
            printf("\n");
        }

        halo_destroy(standard);
        multihalo_destroy(multi);
    }

    CAChainMetrics aggregate = ca_aggregate_metrics(part_metrics, num_partitions);
    ca_print_chain_metrics(&aggregate);

    PerfModelResult chain_model = perf_model_chain(&aggregate, &params);
    perf_model_print_chain(&aggregate, &chain_model, &params);
    if (csv_fp) {
        csv_write_chain(csv_fp, mesh_label, mesh, num_partitions, &params,
                        &aggregate, &chain_model);
        fflush(csv_fp);
    }

    free(part_metrics);
    partitions_destroy(partitions, num_partitions);
    mesh_destroy(mesh);
    loop_chain_destroy(chain);
    loop_chain_analysis_destroy(&analysis);
    if (csv_fp) {
        fclose(csv_fp);
    }
    return 0;
}
