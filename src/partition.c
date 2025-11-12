#include "partition.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <metis.h>

int partition_mesh_metis(Mesh *mesh, int num_partitions, Partition **partitions) {
    if (!mesh || num_partitions < 1) {
        fprintf(stderr, "Error: Invalid mesh or partition count\n");
        return -1;
    }
    
    printf("\n=== Partitioning mesh with METIS ===\n");
    printf("Nodes: %d, Edges: %d, Partitions: %d\n", 
           mesh->num_nodes, mesh->num_edges, num_partitions);
    
    // Build graph for METIS (dual graph based on edge connectivity)
    // For unstructured mesh, we'll partition based on node connectivity
    
    // Create adjacency structure for METIS
    idx_t nvtxs = mesh->num_nodes;  // Number of vertices in graph
    idx_t ncon = 1;                 // Number of constraints
    idx_t nparts = num_partitions;  // Number of partitions
    
    // Build CSR format adjacency graph from mesh connectivity
    idx_t *xadj = (idx_t*)malloc((nvtxs + 1) * sizeof(idx_t));
    
    // First pass: count adjacencies per node
    int total_adjacencies = 0;
    for (int i = 0; i < mesh->num_nodes; i++) {
        xadj[i] = total_adjacencies;
        if (mesh->conn.node_edge_counts) {
            // For each edge connected to this node, add the other node as neighbor
            for (int j = 0; j < mesh->conn.node_edge_counts[i]; j++) {
                int edge_id = mesh->conn.node_to_edges[i][j];
                // Each edge contributes one neighbor (the other node)
                total_adjacencies++;
            }
        }
    }
    xadj[nvtxs] = total_adjacencies;
    
    idx_t *adjncy = (idx_t*)malloc(total_adjacencies * sizeof(idx_t));
    
    // Second pass: populate adjacency list
    int adj_idx = 0;
    for (int i = 0; i < mesh->num_nodes; i++) {
        if (mesh->conn.node_edge_counts) {
            for (int j = 0; j < mesh->conn.node_edge_counts[i]; j++) {
                int edge_id = mesh->conn.node_to_edges[i][j];
                if (edge_id >= 0 && edge_id < mesh->num_edges) {
                    // Find the other node in this edge
                    int other_node = -1;
                    if (mesh->edges[edge_id].nodes[0] == i) {
                        other_node = mesh->edges[edge_id].nodes[1];
                    } else if (mesh->edges[edge_id].nodes[1] == i) {
                        other_node = mesh->edges[edge_id].nodes[0];
                    }
                    
                    if (other_node >= 0 && other_node < mesh->num_nodes) {
                        adjncy[adj_idx++] = other_node;
                    }
                }
            }
        }
    }
    
    // METIS options
    idx_t options[METIS_NOPTIONS];
    METIS_SetDefaultOptions(options);
    options[METIS_OPTION_NUMBERING] = 0;  // C-style numbering
    
    // Output: partition assignment for each node
    idx_t *part = (idx_t*)malloc(nvtxs * sizeof(idx_t));
    idx_t objval;  // Edge-cut value
    
    // Call METIS partitioner
    int ret;
    if (num_partitions == 1) {
        // Single partition - no need to call METIS
        for (int i = 0; i < nvtxs; i++) {
            part[i] = 0;
        }
        objval = 0;
        ret = METIS_OK;
    } else {
        ret = METIS_PartGraphKway(&nvtxs, &ncon, xadj, adjncy,
                                  NULL, NULL, NULL, &nparts, NULL,
                                  NULL, options, &objval, part);
    }
    
    if (ret != METIS_OK) {
        fprintf(stderr, "Error: METIS partitioning failed\n");
        free(xadj);
        free(adjncy);
        free(part);
        return -1;
    }
    
    printf("METIS partitioning complete. Edge-cut: %d\n", (int)objval);
    
    // Convert METIS partition array to int
    int *node_partition = (int*)malloc(mesh->num_nodes * sizeof(int));
    for (int i = 0; i < mesh->num_nodes; i++) {
        node_partition[i] = (int)part[i];
    }
    
    // Create partition structures
    int result = create_partitions_from_assignment(mesh, num_partitions, 
                                                   node_partition, partitions);
    
    // Cleanup
    free(xadj);
    free(adjncy);
    free(part);
    free(node_partition);
    
    return result;
}

int create_partitions_from_assignment(Mesh *mesh, int num_partitions,
                                      int *node_partition, Partition **partitions) {
    // Allocate partition array
    *partitions = (Partition*)calloc(num_partitions, sizeof(Partition));
    if (!*partitions) {
        fprintf(stderr, "Error: Failed to allocate partitions\n");
        return -1;
    }
    
    printf("\nCreating partition structures...\n");
    
    // First pass: count owned elements per partition
    for (int p = 0; p < num_partitions; p++) {
        (*partitions)[p].rank = p;
        (*partitions)[p].num_partitions = num_partitions;
        (*partitions)[p].num_owned_nodes = 0;
        (*partitions)[p].num_owned_edges = 0;
        (*partitions)[p].num_owned_cells = 0;
    }
    
    // Count owned nodes
    for (int i = 0; i < mesh->num_nodes; i++) {
        int p = node_partition[i];
        if (p >= 0 && p < num_partitions) {
            (*partitions)[p].num_owned_nodes++;
        }
    }
    
    // Count owned edges (edge belongs to partition if both nodes are in same partition)
    for (int i = 0; i < mesh->num_edges; i++) {
        int n0 = mesh->edges[i].nodes[0];
        int n1 = mesh->edges[i].nodes[1];
        if (n0 >= 0 && n0 < mesh->num_nodes && n1 >= 0 && n1 < mesh->num_nodes) {
            int p0 = node_partition[n0];
            int p1 = node_partition[n1];
            // Assign edge to partition of first node (we'll handle boundary later)
            if (p0 >= 0 && p0 < num_partitions) {
                (*partitions)[p0].num_owned_edges++;
            }
        }
    }
    
    // Allocate owned element arrays
    for (int p = 0; p < num_partitions; p++) {
        (*partitions)[p].owned_node_ids = (int*)malloc(
            (*partitions)[p].num_owned_nodes * sizeof(int));
        (*partitions)[p].owned_edge_ids = (int*)malloc(
            (*partitions)[p].num_owned_edges * sizeof(int));
    }
    
    // Second pass: populate owned element IDs
    int *node_counts = (int*)calloc(num_partitions, sizeof(int));
    int *edge_counts = (int*)calloc(num_partitions, sizeof(int));
    
    for (int i = 0; i < mesh->num_nodes; i++) {
        int p = node_partition[i];
        if (p >= 0 && p < num_partitions) {
            (*partitions)[p].owned_node_ids[node_counts[p]++] = i;
        }
    }
    
    for (int i = 0; i < mesh->num_edges; i++) {
        int n0 = mesh->edges[i].nodes[0];
        int p0 = node_partition[n0];
        if (p0 >= 0 && p0 < num_partitions) {
            (*partitions)[p0].owned_edge_ids[edge_counts[p0]++] = i;
        }
    }
    
    free(node_counts);
    free(edge_counts);
    
    // Identify boundaries and neighbors for each partition
    for (int p = 0; p < num_partitions; p++) {
        identify_boundary_nodes(mesh, &(*partitions)[p], node_partition);
        identify_neighbors(mesh, &(*partitions)[p], node_partition);
        build_ghost_nodes(mesh, &(*partitions)[p], node_partition);
    }
    
    // Print statistics
    for (int p = 0; p < num_partitions; p++) {
        partition_print_info(&(*partitions)[p]);
    }
    
    return 0;
}

void identify_boundary_nodes(Mesh *mesh, Partition *part, int *node_partition) {
    // A node is on the boundary if it has an edge to a node in another partition
    int *is_boundary = (int*)calloc(part->num_owned_nodes, sizeof(int));
    int boundary_count = 0;
    
    for (int i = 0; i < part->num_owned_nodes; i++) {
        int node_id = part->owned_node_ids[i];
        
        // Check all edges connected to this node
        if (mesh->conn.node_edge_counts) {
            for (int j = 0; j < mesh->conn.node_edge_counts[node_id]; j++) {
                int edge_id = mesh->conn.node_to_edges[node_id][j];
                if (edge_id >= 0 && edge_id < mesh->num_edges) {
                    // Check the other node in this edge
                    int other_node = -1;
                    if (mesh->edges[edge_id].nodes[0] == node_id) {
                        other_node = mesh->edges[edge_id].nodes[1];
                    } else {
                        other_node = mesh->edges[edge_id].nodes[0];
                    }
                    
                    if (other_node >= 0 && other_node < mesh->num_nodes) {
                        if (node_partition[other_node] != part->rank) {
                            // This node connects to another partition
                            is_boundary[i] = 1;
                            boundary_count++;
                            break;
                        }
                    }
                }
            }
        }
    }
    
    // Allocate and populate boundary node list
    part->num_boundary_nodes = boundary_count;
    part->boundary_node_ids = (int*)malloc(boundary_count * sizeof(int));
    
    int idx = 0;
    for (int i = 0; i < part->num_owned_nodes; i++) {
        if (is_boundary[i]) {
            part->boundary_node_ids[idx++] = i;  // Index into owned_node_ids
        }
    }
    
    free(is_boundary);
}

void identify_neighbors(Mesh *mesh, Partition *part, int *node_partition) {
    // Find all unique partition IDs that share nodes with this partition
    int *neighbor_set = (int*)calloc(part->num_partitions, sizeof(int));
    int neighbor_count = 0;
    
    // Check all boundary nodes
    for (int i = 0; i < part->num_boundary_nodes; i++) {
        int local_idx = part->boundary_node_ids[i];
        int node_id = part->owned_node_ids[local_idx];
        
        // Check all edges connected to this boundary node
        if (mesh->conn.node_edge_counts) {
            for (int j = 0; j < mesh->conn.node_edge_counts[node_id]; j++) {
                int edge_id = mesh->conn.node_to_edges[node_id][j];
                if (edge_id >= 0 && edge_id < mesh->num_edges) {
                    // Check other node
                    int other_node = -1;
                    if (mesh->edges[edge_id].nodes[0] == node_id) {
                        other_node = mesh->edges[edge_id].nodes[1];
                    } else {
                        other_node = mesh->edges[edge_id].nodes[0];
                    }
                    
                    if (other_node >= 0 && other_node < mesh->num_nodes) {
                        int other_partition = node_partition[other_node];
                        if (other_partition != part->rank && !neighbor_set[other_partition]) {
                            neighbor_set[other_partition] = 1;
                            neighbor_count++;
                        }
                    }
                }
            }
        }
    }
    
    // Allocate neighbor arrays
    part->num_neighbors = neighbor_count;
    part->neighbor_ranks = (int*)malloc(neighbor_count * sizeof(int));
    part->shared_nodes_per_neighbor = (int**)calloc(neighbor_count, sizeof(int*));
    part->num_shared_nodes_per_neighbor = (int*)calloc(neighbor_count, sizeof(int));
    
    // Populate neighbor ranks
    int idx = 0;
    for (int p = 0; p < part->num_partitions; p++) {
        if (neighbor_set[p]) {
            part->neighbor_ranks[idx++] = p;
        }
    }
    
    // For each neighbor, find shared nodes
    for (int n = 0; n < part->num_neighbors; n++) {
        int neighbor_rank = part->neighbor_ranks[n];
        
        // Count shared nodes with this neighbor
        int shared_count = 0;
        for (int i = 0; i < part->num_boundary_nodes; i++) {
            int local_idx = part->boundary_node_ids[i];
            int node_id = part->owned_node_ids[local_idx];
            
            // Check if this node connects to the neighbor
            int connects_to_neighbor = 0;
            if (mesh->conn.node_edge_counts) {
                for (int j = 0; j < mesh->conn.node_edge_counts[node_id]; j++) {
                    int edge_id = mesh->conn.node_to_edges[node_id][j];
                    if (edge_id >= 0 && edge_id < mesh->num_edges) {
                        int other_node = -1;
                        if (mesh->edges[edge_id].nodes[0] == node_id) {
                            other_node = mesh->edges[edge_id].nodes[1];
                        } else {
                            other_node = mesh->edges[edge_id].nodes[0];
                        }
                        
                        if (other_node >= 0 && other_node < mesh->num_nodes &&
                            node_partition[other_node] == neighbor_rank) {
                            connects_to_neighbor = 1;
                            break;
                        }
                    }
                }
            }
            
            if (connects_to_neighbor) {
                shared_count++;
            }
        }
        
        // Allocate and populate shared nodes for this neighbor
        part->num_shared_nodes_per_neighbor[n] = shared_count;
        part->shared_nodes_per_neighbor[n] = (int*)malloc(shared_count * sizeof(int));
        
        int shared_idx = 0;
        for (int i = 0; i < part->num_boundary_nodes; i++) {
            int local_idx = part->boundary_node_ids[i];
            int node_id = part->owned_node_ids[local_idx];
            
            int connects_to_neighbor = 0;
            if (mesh->conn.node_edge_counts) {
                for (int j = 0; j < mesh->conn.node_edge_counts[node_id]; j++) {
                    int edge_id = mesh->conn.node_to_edges[node_id][j];
                    if (edge_id >= 0 && edge_id < mesh->num_edges) {
                        int other_node = -1;
                        if (mesh->edges[edge_id].nodes[0] == node_id) {
                            other_node = mesh->edges[edge_id].nodes[1];
                        } else {
                            other_node = mesh->edges[edge_id].nodes[0];
                        }
                        
                        if (other_node >= 0 && other_node < mesh->num_nodes &&
                            node_partition[other_node] == neighbor_rank) {
                            connects_to_neighbor = 1;
                            break;
                        }
                    }
                }
            }
            
            if (connects_to_neighbor) {
                part->shared_nodes_per_neighbor[n][shared_idx++] = node_id;
            }
        }
    }
    
    free(neighbor_set);
}

void build_ghost_nodes(Mesh *mesh, Partition *part, int *node_partition) {
    // Ghost nodes are nodes in neighboring partitions that are connected to our owned nodes
    // We need them to execute loops on our owned edges/cells
    
    int *ghost_set = (int*)calloc(mesh->num_nodes, sizeof(int));
    int ghost_count = 0;
    
    // For each owned edge, check if it connects to a node in another partition
    for (int i = 0; i < part->num_owned_edges; i++) {
        int edge_id = part->owned_edge_ids[i];
        int n0 = mesh->edges[edge_id].nodes[0];
        int n1 = mesh->edges[edge_id].nodes[1];
        
        // If one of the nodes is not in our partition, it's a ghost
        if (node_partition[n0] != part->rank && !ghost_set[n0]) {
            ghost_set[n0] = 1;
            ghost_count++;
        }
        if (node_partition[n1] != part->rank && !ghost_set[n1]) {
            ghost_set[n1] = 1;
            ghost_count++;
        }
    }
    
    // Allocate ghost node arrays
    part->num_ghost_nodes = ghost_count;
    part->ghost_node_ids = (int*)malloc(ghost_count * sizeof(int));
    part->ghost_node_owners = (int*)malloc(ghost_count * sizeof(int));
    
    int idx = 0;
    for (int i = 0; i < mesh->num_nodes; i++) {
        if (ghost_set[i]) {
            part->ghost_node_ids[idx] = i;
            part->ghost_node_owners[idx] = node_partition[i];
            idx++;
        }
    }
    
    free(ghost_set);
}

void partition_print_info(const Partition *part) {
    printf("\n--- Partition %d ---\n", part->rank);
    printf("  Owned nodes: %d\n", part->num_owned_nodes);
    printf("  Owned edges: %d\n", part->num_owned_edges);
    printf("  Boundary nodes: %d (%.1f%%)\n", 
           part->num_boundary_nodes,
           100.0 * part->num_boundary_nodes / part->num_owned_nodes);
    printf("  Ghost nodes: %d\n", part->num_ghost_nodes);
    printf("  Neighbors: %d\n", part->num_neighbors);
    
    if (part->num_neighbors > 0) {
        printf("  Neighbor ranks: ");
        for (int i = 0; i < part->num_neighbors; i++) {
            printf("%d ", part->neighbor_ranks[i]);
        }
        printf("\n");
        
        printf("  Shared nodes per neighbor: ");
        for (int i = 0; i < part->num_neighbors; i++) {
            printf("%d ", part->num_shared_nodes_per_neighbor[i]);
        }
        printf("\n");
    }
}

void partition_destroy(Partition *part) {
    if (!part) return;
    
    if (part->owned_node_ids) free(part->owned_node_ids);
    if (part->owned_edge_ids) free(part->owned_edge_ids);
    if (part->owned_cell_ids) free(part->owned_cell_ids);
    if (part->boundary_node_ids) free(part->boundary_node_ids);
    if (part->boundary_edge_ids) free(part->boundary_edge_ids);
    if (part->neighbor_ranks) free(part->neighbor_ranks);
    
    if (part->shared_nodes_per_neighbor) {
        for (int i = 0; i < part->num_neighbors; i++) {
            if (part->shared_nodes_per_neighbor[i]) {
                free(part->shared_nodes_per_neighbor[i]);
            }
        }
        free(part->shared_nodes_per_neighbor);
    }
    if (part->num_shared_nodes_per_neighbor) {
        free(part->num_shared_nodes_per_neighbor);
    }
    
    if (part->ghost_node_ids) free(part->ghost_node_ids);
    if (part->ghost_node_owners) free(part->ghost_node_owners);
}

void partitions_destroy(Partition *partitions, int num_partitions) {
    if (!partitions) return;
    
    for (int i = 0; i < num_partitions; i++) {
        partition_destroy(&partitions[i]);
    }
    free(partitions);
}
