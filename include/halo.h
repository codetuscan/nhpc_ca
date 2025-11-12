#ifndef HALO_H
#define HALO_H

#include "mesh.h"
#include "partition.h"

/**
 * Single-layer halo exchange description for one partition
 */
typedef struct {
    int depth;                   // Halo depth (1 for single-layer)
    
    int num_neighbors;           // Number of neighboring partitions
    int *neighbor_ranks;         // Neighbor rank IDs (size num_neighbors)
    
    // Owned nodes we need to send to neighbors
    int total_send_nodes;        // Total nodes sent across all neighbors
    int *send_counts;            // send_counts[i] nodes sent to neighbor i
    int **send_node_globals;     // Global node IDs to send per neighbor
    int **send_node_locals;      // Local indices in owned array per neighbor
    
    // Ghost nodes we need to receive from neighbors
    int total_recv_nodes;        // Total nodes received across all neighbors
    int *recv_counts;            // recv_counts[i] nodes received from neighbor i
    int **recv_node_globals;     // Global node IDs to receive per neighbor
    int **recv_node_local_ids;   // Local indices into ghost array per neighbor
} Halo;

/**
 * Build a single-layer halo (standard OP2 style) for a partition
 */
Halo* halo_build_single_layer(const Mesh *mesh, const Partition *part);

/**
 * Print halo information
 */
void halo_print_info(const Halo *halo);

/**
 * Free halo memory
 */
void halo_destroy(Halo *halo);

/**
 * Multi-layer halo description (Communication-Avoiding depth > 1)
 */
typedef struct {
    int depth;                   // Maximum halo depth (>=1)
    int total_recv_nodes;        // Total unique ghost nodes across all layers

    int num_layers;              // Equals depth, but stored for clarity
    int *layer_total_counts;     // Number of ghost nodes required at each layer

    int num_neighbors;           // Neighbor partitions (same as partition struct)
    int *neighbor_ranks;         // Neighbor ranks array
    int **layer_neighbor_counts; // layer_neighbor_counts[d][n] nodes from neighbor n at depth (d+1)
} MultiLayerHalo;

/**
 * Build a multi-layer halo up to the requested depth for a specific partition
 */
MultiLayerHalo* halo_build_multi_layer(const Mesh *mesh,
                                       const Partition *partitions,
                                       int num_partitions,
                                       int target_rank,
                                       int max_depth);

/**
 * Print multi-layer halo summary information
 */
void multihalo_print_info(const MultiLayerHalo *multi);

/**
 * Free multi-layer halo memory
 */
void multihalo_destroy(MultiLayerHalo *multi);

#endif // HALO_H
