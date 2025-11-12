#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mesh.h"
#include "mesh_loader.h"
#include "partition.h"
#include "halo.h"

static Mesh* create_test_mesh(int size) {
    int num_nodes = (size + 1) * (size + 1);
    int num_edges = 2 * size * (size + 1);
    int num_cells = size * size;

    printf("Creating test mesh: %dx%d grid\n", size, size);
    printf("  Nodes: %d, Edges: %d, Cells: %d\n", num_nodes, num_edges, num_cells);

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

int main(int argc, char **argv) {
    printf("=================================================\n");
    printf("  MPI_OP2 Communication-Avoiding Demo\n");
    printf("  Phase 3: Single-Layer Halo Construction\n");
    printf("=================================================\n\n");

    int num_partitions = 4;
    int use_test_mesh = 1;
    int grid_size = 20;
    int multi_depth = 3;  // default multi-layer depth

    if (argc > 1) {
        if (strcmp(argv[1], "--real") == 0) {
            use_test_mesh = 0;
        } else {
            grid_size = atoi(argv[1]);
            if (grid_size < 2) grid_size = 2;
            if (grid_size > 200) grid_size = 200;
        }
    }
    if (argc > 2) {
        num_partitions = atoi(argv[2]);
        if (num_partitions < 1) num_partitions = 1;
        if (num_partitions > 64) num_partitions = 64;
    }
    if (argc > 3) {
        multi_depth = atoi(argv[3]);
        if (multi_depth < 1) multi_depth = 1;
        if (multi_depth > 6) multi_depth = 6;  // limit to keep expansion manageable
    }

    printf("Number of partitions: %d\n\n", num_partitions);

    Mesh *mesh = NULL;
    if (use_test_mesh) {
        mesh = create_test_mesh(grid_size);
    } else {
        printf("Loading real mesh: data/m6wing.h5\n");
        mesh = load_mesh_hdf5("data/m6wing.h5");
    }

    if (!mesh) {
        fprintf(stderr, "Failed to create/load mesh\n");
        return 1;
    }

    mesh_print_info(mesh);

    Partition *partitions = NULL;
    if (partition_mesh_metis(mesh, num_partitions, &partitions) != 0 || !partitions) {
        fprintf(stderr, "Failed to partition mesh\n");
        mesh_destroy(mesh);
        return 1;
    }

    printf("\n=== Building single-layer halos ===\n");

    int total_send = 0;
    int total_recv = 0;

    for (int i = 0; i < num_partitions; i++) {
        Halo *halo = halo_build_single_layer(mesh, &partitions[i]);
        if (!halo) {
            fprintf(stderr, "Partition %d: failed to build halo\n", i);
            continue;
        }
        printf("\nPartition %d halo summary:\n", i);
        halo_print_info(halo);
        total_send += halo->total_send_nodes;
        total_recv += halo->total_recv_nodes;
        halo_destroy(halo);
    }

    printf("\n=== Halo Summary Across Partitions ===\n");
    printf("Total send nodes: %d\n", total_send);
    printf("Total receive nodes: %d\n", total_recv);

    printf("\n=== Building multi-layer halos (depth %d) ===\n", multi_depth);
    int multi_total = 0;
    for (int i = 0; i < num_partitions; i++) {
        MultiLayerHalo *multi = halo_build_multi_layer(mesh, partitions, num_partitions, i, multi_depth);
        if (!multi) {
            fprintf(stderr, "Partition %d: failed to build multi-layer halo\n", i);
            continue;
        }
        printf("\nPartition %d multi-layer halo:\n", i);
        multihalo_print_info(multi);
        multi_total += multi->total_recv_nodes;
        multihalo_destroy(multi);
    }

    printf("\n=== Multi-layer Halo Summary ===\n");
    printf("Total ghost nodes across partitions (depth %d): %d\n", multi_depth, multi_total);

    printf("\n=================================================\n");
    printf("Phase 3 complete: Halo construction (single & multi-layer)!\n");
    printf("=================================================\n\n");

    partitions_destroy(partitions, num_partitions);
    mesh_destroy(mesh);
    return 0;
}
