#include "halo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int* build_global_to_local_map(const Mesh *mesh, const Partition *part) {
    int *map = (int*)malloc(mesh->num_nodes * sizeof(int));
    if (!map) return NULL;
    for (int i = 0; i < mesh->num_nodes; i++) {
        map[i] = -1;
    }
    for (int i = 0; i < part->num_owned_nodes; i++) {
        int global_id = part->owned_node_ids[i];
        if (global_id >= 0 && global_id < mesh->num_nodes) {
            map[global_id] = i;
        }
    }
    return map;
}

static int* build_ghost_global_to_local(const Mesh *mesh, const Partition *part) {
    int *map = (int*)malloc(mesh->num_nodes * sizeof(int));
    if (!map) return NULL;
    for (int i = 0; i < mesh->num_nodes; i++) {
        map[i] = -1;
    }
    for (int i = 0; i < part->num_ghost_nodes; i++) {
        int global_id = part->ghost_node_ids[i];
        if (global_id >= 0 && global_id < mesh->num_nodes) {
            map[global_id] = i;
        }
    }
    return map;
}

Halo* halo_build_single_layer(const Mesh *mesh, const Partition *part) {
    if (!mesh || !part) {
        fprintf(stderr, "Error: halo_build_single_layer called with NULL pointers\n");
        return NULL;
    }

    Halo *halo = (Halo*)calloc(1, sizeof(Halo));
    if (!halo) {
        fprintf(stderr, "Error: Failed to allocate halo structure\n");
        return NULL;
    }

    halo->depth = 1;
    halo->num_neighbors = part->num_neighbors;

    if (part->num_neighbors == 0) {
        halo->neighbor_ranks = NULL;
        halo->send_counts = NULL;
        halo->send_node_globals = NULL;
        halo->send_node_locals = NULL;
        halo->recv_counts = NULL;
        halo->recv_node_globals = NULL;
        halo->recv_node_local_ids = NULL;
        halo->total_send_nodes = 0;
        halo->total_recv_nodes = 0;
        return halo;
    }

    // Copy neighbor ranks
    halo->neighbor_ranks = (int*)malloc(part->num_neighbors * sizeof(int));
    halo->send_counts = (int*)calloc(part->num_neighbors, sizeof(int));
    halo->recv_counts = (int*)calloc(part->num_neighbors, sizeof(int));
    halo->send_node_globals = (int**)calloc(part->num_neighbors, sizeof(int*));
    halo->send_node_locals = (int**)calloc(part->num_neighbors, sizeof(int*));
    halo->recv_node_globals = (int**)calloc(part->num_neighbors, sizeof(int*));
    halo->recv_node_local_ids = (int**)calloc(part->num_neighbors, sizeof(int*));

    if (!halo->neighbor_ranks || !halo->send_counts || !halo->recv_counts ||
        !halo->send_node_globals || !halo->send_node_locals ||
        !halo->recv_node_globals || !halo->recv_node_local_ids) {
        fprintf(stderr, "Error: Failed to allocate halo neighbor arrays\n");
        halo_destroy(halo);
        return NULL;
    }

    for (int i = 0; i < part->num_neighbors; i++) {
        halo->neighbor_ranks[i] = part->neighbor_ranks[i];
    }

    // Build maps for fast lookup
    int *owned_map = build_global_to_local_map(mesh, part);
    int *ghost_map = build_ghost_global_to_local(mesh, part);

    if (!owned_map || !ghost_map) {
        fprintf(stderr, "Error: Failed to allocate halo mapping arrays\n");
        free(owned_map);
        free(ghost_map);
        halo_destroy(halo);
        return NULL;
    }

    // Build send lists (owned boundary nodes shared with neighbors)
    for (int n = 0; n < part->num_neighbors; n++) {
        int count = part->num_shared_nodes_per_neighbor[n];
        halo->send_counts[n] = count;
        if (count > 0) {
            halo->send_node_globals[n] = (int*)malloc(count * sizeof(int));
            halo->send_node_locals[n] = (int*)malloc(count * sizeof(int));
            if (!halo->send_node_globals[n] || !halo->send_node_locals[n]) {
                fprintf(stderr, "Error: Failed to allocate send node arrays\n");
                free(owned_map);
                free(ghost_map);
                halo_destroy(halo);
                return NULL;
            }

            for (int i = 0; i < count; i++) {
                int global_id = part->shared_nodes_per_neighbor[n][i];
                int local_idx = -1;
                if (global_id >= 0 && global_id < mesh->num_nodes) {
                    local_idx = owned_map[global_id];
                }
                halo->send_node_globals[n][i] = global_id;
                halo->send_node_locals[n][i] = local_idx;
                halo->total_send_nodes++;
            }
        }
    }

    // Build neighbor index map to group ghost nodes
    int *neighbor_index = (int*)malloc(part->num_partitions * sizeof(int));
    if (!neighbor_index) {
        fprintf(stderr, "Error: Failed to allocate neighbor index map\n");
        free(owned_map);
        free(ghost_map);
        halo_destroy(halo);
        return NULL;
    }
    for (int i = 0; i < part->num_partitions; i++) {
        neighbor_index[i] = -1;
    }
    for (int i = 0; i < part->num_neighbors; i++) {
        int rank = part->neighbor_ranks[i];
        if (rank >= 0 && rank < part->num_partitions) {
            neighbor_index[rank] = i;
        }
    }

    // Count ghost nodes per neighbor
    for (int i = 0; i < part->num_ghost_nodes; i++) {
        int owner = part->ghost_node_owners[i];
        if (owner >= 0 && owner < part->num_partitions) {
            int idx = neighbor_index[owner];
            if (idx >= 0) {
                halo->recv_counts[idx]++;
            }
        }
    }

    // Allocate and populate receive lists
    for (int n = 0; n < part->num_neighbors; n++) {
        int count = halo->recv_counts[n];
        if (count > 0) {
            halo->recv_node_globals[n] = (int*)malloc(count * sizeof(int));
            halo->recv_node_local_ids[n] = (int*)malloc(count * sizeof(int));
            if (!halo->recv_node_globals[n] || !halo->recv_node_local_ids[n]) {
                fprintf(stderr, "Error: Failed to allocate receive node arrays\n");
                free(owned_map);
                free(ghost_map);
                free(neighbor_index);
                halo_destroy(halo);
                return NULL;
            }
        }
    }

    int *recv_offsets = (int*)calloc(part->num_neighbors, sizeof(int));
    if (!recv_offsets) {
        fprintf(stderr, "Error: Failed to allocate receive offsets\n");
        free(owned_map);
        free(ghost_map);
        free(neighbor_index);
        halo_destroy(halo);
        return NULL;
    }

    for (int i = 0; i < part->num_ghost_nodes; i++) {
        int global_id = part->ghost_node_ids[i];
        int owner = part->ghost_node_owners[i];
        if (owner >= 0 && owner < part->num_partitions) {
            int idx = neighbor_index[owner];
            if (idx >= 0) {
                int offset = recv_offsets[idx];
                halo->recv_node_globals[idx][offset] = global_id;
                int local_id = -1;
                if (global_id >= 0 && global_id < mesh->num_nodes) {
                    local_id = ghost_map[global_id];
                }
                halo->recv_node_local_ids[idx][offset] = local_id;
                recv_offsets[idx]++;
                halo->total_recv_nodes++;
            }
        }
    }

    free(recv_offsets);
    free(neighbor_index);
    free(owned_map);
    free(ghost_map);

    return halo;
}

void halo_print_info(const Halo *halo) {
    if (!halo) {
        printf("Halo: NULL\n");
        return;
    }

    printf("\n--- Halo (depth %d) ---\n", halo->depth);
    printf("Neighbors: %d\n", halo->num_neighbors);
    printf("Total send nodes: %d\n", halo->total_send_nodes);
    printf("Total receive nodes: %d\n", halo->total_recv_nodes);

    for (int i = 0; i < halo->num_neighbors; i++) {
        int send = halo->send_counts ? halo->send_counts[i] : 0;
        int recv = halo->recv_counts ? halo->recv_counts[i] : 0;
        printf("  Neighbor %d -> send %d, recv %d\n", 
               halo->neighbor_ranks ? halo->neighbor_ranks[i] : -1,
               send, recv);
    }
}

void halo_destroy(Halo *halo) {
    if (!halo) return;

    if (halo->neighbor_ranks) free(halo->neighbor_ranks);
    if (halo->send_counts) free(halo->send_counts);
    if (halo->recv_counts) free(halo->recv_counts);

    if (halo->send_node_globals) {
        for (int i = 0; i < halo->num_neighbors; i++) {
            if (halo->send_node_globals[i]) free(halo->send_node_globals[i]);
        }
        free(halo->send_node_globals);
    }
    if (halo->send_node_locals) {
        for (int i = 0; i < halo->num_neighbors; i++) {
            if (halo->send_node_locals[i]) free(halo->send_node_locals[i]);
        }
        free(halo->send_node_locals);
    }

    if (halo->recv_node_globals) {
        for (int i = 0; i < halo->num_neighbors; i++) {
            if (halo->recv_node_globals[i]) free(halo->recv_node_globals[i]);
        }
        free(halo->recv_node_globals);
    }
    if (halo->recv_node_local_ids) {
        for (int i = 0; i < halo->num_neighbors; i++) {
            if (halo->recv_node_local_ids[i]) free(halo->recv_node_local_ids[i]);
        }
        free(halo->recv_node_local_ids);
    }

    free(halo);
}

// --- Multi-layer halo helpers -------------------------------------------------

static int* build_owner_map(const Mesh *mesh, const Partition *partitions, int num_partitions) {
    int *owner = (int*)malloc(mesh->num_nodes * sizeof(int));
    if (!owner) return NULL;
    for (int i = 0; i < mesh->num_nodes; i++) {
        owner[i] = -1;
    }
    for (int p = 0; p < num_partitions; p++) {
        const Partition *part = &partitions[p];
        for (int i = 0; i < part->num_owned_nodes; i++) {
            int node_id = part->owned_node_ids[i];
            if (node_id >= 0 && node_id < mesh->num_nodes) {
                owner[node_id] = part->rank;
            }
        }
    }
    return owner;
}

MultiLayerHalo* halo_build_multi_layer(const Mesh *mesh,
                                       const Partition *partitions,
                                       int num_partitions,
                                       int target_rank,
                                       int max_depth) {
    if (!mesh || !partitions || num_partitions <= 0) {
        fprintf(stderr, "Error: halo_build_multi_layer received invalid arguments\n");
        return NULL;
    }
    if (target_rank < 0 || target_rank >= num_partitions) {
        fprintf(stderr, "Error: halo_build_multi_layer target rank out of range\n");
        return NULL;
    }
    if (max_depth < 1) max_depth = 1;

    const Partition *part = &partitions[target_rank];

    MultiLayerHalo *multi = (MultiLayerHalo*)calloc(1, sizeof(MultiLayerHalo));
    if (!multi) {
        fprintf(stderr, "Error: Failed to allocate MultiLayerHalo\n");
        return NULL;
    }

    multi->depth = max_depth;
    multi->num_layers = max_depth;
    multi->num_neighbors = part->num_neighbors;
    multi->total_recv_nodes = 0;

    if (part->num_neighbors > 0) {
        multi->neighbor_ranks = (int*)malloc(part->num_neighbors * sizeof(int));
        if (!multi->neighbor_ranks) {
            fprintf(stderr, "Error: Failed to allocate neighbor ranks for multi-layer halo\n");
            multihalo_destroy(multi);
            return NULL;
        }
        for (int i = 0; i < part->num_neighbors; i++) {
            multi->neighbor_ranks[i] = part->neighbor_ranks[i];
        }
    }

    multi->layer_total_counts = (int*)calloc(max_depth, sizeof(int));
    multi->layer_neighbor_counts = (int**)calloc(max_depth, sizeof(int*));
    if (!multi->layer_total_counts || !multi->layer_neighbor_counts) {
        fprintf(stderr, "Error: Failed to allocate multi-layer count arrays\n");
        multihalo_destroy(multi);
        return NULL;
    }

    for (int d = 0; d < max_depth; d++) {
        if (part->num_neighbors > 0) {
            multi->layer_neighbor_counts[d] = (int*)calloc(part->num_neighbors, sizeof(int));
            if (!multi->layer_neighbor_counts[d]) {
                fprintf(stderr, "Error: Failed to allocate neighbor layer counts\n");
                multihalo_destroy(multi);
                return NULL;
            }
        } else {
            multi->layer_neighbor_counts[d] = NULL;
        }
    }

    // Build owner map for nodes
    int *owner_map = build_owner_map(mesh, partitions, num_partitions);
    if (!owner_map) {
        fprintf(stderr, "Error: Failed to build node owner map\n");
        multihalo_destroy(multi);
        return NULL;
    }

    // Prepare BFS data structures
    int *node_depth = (int*)malloc(mesh->num_nodes * sizeof(int));
    int *queue = (int*)malloc(mesh->num_nodes * sizeof(int));
    if (!node_depth || !queue) {
        fprintf(stderr, "Error: Failed to allocate BFS buffers for multi-layer halo\n");
        free(owner_map);
        free(node_depth);
        free(queue);
        multihalo_destroy(multi);
        return NULL;
    }

    for (int i = 0; i < mesh->num_nodes; i++) {
        node_depth[i] = -1;
    }

    int front = 0;
    int back = 0;

    // Initialize queue with owned nodes (depth 0)
    for (int i = 0; i < part->num_owned_nodes; i++) {
        int node_id = part->owned_node_ids[i];
        if (node_id < 0 || node_id >= mesh->num_nodes) continue;
        if (node_depth[node_id] == -1) {
            node_depth[node_id] = 0;
            queue[back++] = node_id;
        }
    }

    // BFS up to max_depth
    while (front < back) {
        int node = queue[front++];
        int depth = node_depth[node];
        if (depth >= max_depth) continue;

        if (!mesh->conn.node_to_edges || !mesh->conn.node_edge_counts) {
            continue;
        }

        for (int e = 0; e < mesh->conn.node_edge_counts[node]; e++) {
            int edge_id = mesh->conn.node_to_edges[node][e];
            if (edge_id < 0 || edge_id >= mesh->num_edges) continue;

            int other = mesh->edges[edge_id].nodes[0];
            if (other == node) {
                other = mesh->edges[edge_id].nodes[1];
            }
            if (other < 0 || other >= mesh->num_nodes) continue;

            if (node_depth[other] == -1) {
                node_depth[other] = depth + 1;
                queue[back++] = other;
            }
        }
    }

    // Map neighbor ranks to indices for quick lookup
    int *neighbor_index = NULL;
    if (part->num_neighbors > 0) {
        neighbor_index = (int*)malloc(part->num_partitions * sizeof(int));
        if (!neighbor_index) {
            fprintf(stderr, "Error: Failed to allocate neighbor index map\n");
            free(owner_map);
            free(node_depth);
            free(queue);
            multihalo_destroy(multi);
            return NULL;
        }
        for (int i = 0; i < part->num_partitions; i++) {
            neighbor_index[i] = -1;
        }
        for (int n = 0; n < part->num_neighbors; n++) {
            int rank = part->neighbor_ranks[n];
            if (rank >= 0 && rank < part->num_partitions) {
                neighbor_index[rank] = n;
            }
        }
    }

    // Count nodes per layer and per neighbor
    for (int node = 0; node < mesh->num_nodes; node++) {
        int depth = node_depth[node];
        if (depth >= 1 && depth <= max_depth) {
            int owner = owner_map[node];
            if (owner >= 0 && owner != part->rank) {
                int layer_idx = depth - 1;
                multi->layer_total_counts[layer_idx]++;
                multi->total_recv_nodes++;
                if (neighbor_index) {
                    int idx = neighbor_index[owner];
                    if (idx >= 0) {
                        multi->layer_neighbor_counts[layer_idx][idx]++;
                    }
                }
            }
        }
    }

    free(neighbor_index);
    free(owner_map);
    free(node_depth);
    free(queue);

    return multi;
}

void multihalo_print_info(const MultiLayerHalo *multi) {
    if (!multi) {
        printf("Multi-layer halo: NULL\n");
        return;
    }

    printf("\n--- Multi-layer Halo (depth %d) ---\n", multi->depth);
    printf("Total ghost nodes (unique): %d\n", multi->total_recv_nodes);

    for (int d = 0; d < multi->num_layers; d++) {
        printf("  Layer %d: %d nodes", d + 1, multi->layer_total_counts[d]);
        if (multi->num_neighbors > 0 && multi->layer_neighbor_counts[d]) {
            printf("  [");
            for (int n = 0; n < multi->num_neighbors; n++) {
                printf(" P%d:%d", multi->neighbor_ranks ? multi->neighbor_ranks[n] : n,
                       multi->layer_neighbor_counts[d][n]);
                if (n < multi->num_neighbors - 1) printf(",");
            }
            printf(" ]");
        }
        printf("\n");
    }
}

void multihalo_destroy(MultiLayerHalo *multi) {
    if (!multi) return;

    if (multi->neighbor_ranks) free(multi->neighbor_ranks);
    if (multi->layer_total_counts) free(multi->layer_total_counts);
    if (multi->layer_neighbor_counts) {
        for (int d = 0; d < multi->num_layers; d++) {
            if (multi->layer_neighbor_counts[d]) free(multi->layer_neighbor_counts[d]);
        }
        free(multi->layer_neighbor_counts);
    }

    free(multi);
}
