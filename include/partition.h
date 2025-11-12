#ifndef PARTITION_H
#define PARTITION_H

#include "mesh.h"

/**
 * Partition structure representing a subset of the mesh owned by one MPI rank
 */
typedef struct {
    int rank;                    // Partition ID (simulates MPI rank)
    int num_partitions;          // Total number of partitions
    
    // Owned elements
    int num_owned_nodes;
    int num_owned_edges;
    int num_owned_cells;
    int *owned_node_ids;         // Global IDs of owned nodes
    int *owned_edge_ids;         // Global IDs of owned edges
    int *owned_cell_ids;         // Global IDs of owned cells
    
    // Boundary elements (owned elements on partition boundary)
    int num_boundary_nodes;
    int *boundary_node_ids;      // Indices into owned_node_ids
    
    int num_boundary_edges;
    int *boundary_edge_ids;      // Indices into owned_edge_ids
    
    // Neighbor partitions
    int num_neighbors;
    int *neighbor_ranks;         // Ranks of neighboring partitions
    
    // For each neighbor, store shared boundary nodes
    int **shared_nodes_per_neighbor;  // shared_nodes_per_neighbor[i] = array of node IDs
    int *num_shared_nodes_per_neighbor;
    
    // Ghost elements (elements owned by neighbors but needed locally)
    int num_ghost_nodes;
    int *ghost_node_ids;         // Global IDs of ghost nodes
    int *ghost_node_owners;      // Which partition owns each ghost node
    
    int num_ghost_edges;
    int *ghost_edge_ids;
    int *ghost_edge_owners;
} Partition;

/**
 * Partition mesh using METIS (graph partitioning)
 * For simplicity, we'll use edge-based partitioning
 */
int partition_mesh_metis(Mesh *mesh, int num_partitions, Partition **partitions);

/**
 * Create partition structures from METIS partition array
 */
int create_partitions_from_assignment(Mesh *mesh, int num_partitions, 
                                      int *node_partition, Partition **partitions);

/**
 * Identify boundary nodes for each partition
 */
void identify_boundary_nodes(Mesh *mesh, Partition *part, int *node_partition);

/**
 * Identify neighboring partitions and shared boundaries
 */
void identify_neighbors(Mesh *mesh, Partition *part, int *node_partition);

/**
 * Build ghost node lists for each partition
 */
void build_ghost_nodes(Mesh *mesh, Partition *part, int *node_partition);

/**
 * Print partition statistics
 */
void partition_print_info(const Partition *part);

/**
 * Free partition memory
 */
void partition_destroy(Partition *part);

/**
 * Free array of partitions
 */
void partitions_destroy(Partition *partitions, int num_partitions);

#endif // PARTITION_H
