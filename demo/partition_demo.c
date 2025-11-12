#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mesh.h"
#include "mesh_loader.h"
#include "partition.h"

// Create a simple test mesh for demonstration
Mesh* create_test_mesh(int size) {
    // Create a 2D grid mesh of size x size
    int num_nodes = (size + 1) * (size + 1);
    int num_edges = 2 * size * (size + 1) + size * size;  // horizontal + vertical + diagonal
    int num_cells = size * size;
    
    printf("Creating test mesh: %dx%d grid\n", size, size);
    printf("  Nodes: %d, Edges: %d, Cells: %d\n", num_nodes, num_edges, num_cells);
    
    Mesh *mesh = mesh_create(num_nodes, num_edges, num_cells);
    if (!mesh) return NULL;
    
    // Create grid nodes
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
    
    // Create edges (simplified - just horizontal and vertical)
    int edge_id = 0;
    // Horizontal edges
    for (int j = 0; j <= size; j++) {
        for (int i = 0; i < size; i++) {
            mesh->edges[edge_id].id = edge_id;
            mesh->edges[edge_id].nodes[0] = j * (size + 1) + i;
            mesh->edges[edge_id].nodes[1] = j * (size + 1) + i + 1;
            edge_id++;
        }
    }
    // Vertical edges
    for (int j = 0; j < size; j++) {
        for (int i = 0; i <= size; i++) {
            mesh->edges[edge_id].id = edge_id;
            mesh->edges[edge_id].nodes[0] = j * (size + 1) + i;
            mesh->edges[edge_id].nodes[1] = (j + 1) * (size + 1) + i;
            edge_id++;
        }
    }
    
    // Create quad cells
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
    printf("  Phase 2: Mesh Partitioning\n");
    printf("=================================================\n\n");
    
    int num_partitions = 4;  // Default to 4 partitions
    int use_test_mesh = 1;   // Use simple test mesh by default
    int grid_size = 20;      // 20x20 grid = 441 nodes (manageable)
    
    // Parse command line arguments
    if (argc > 1) {
        if (strcmp(argv[1], "--real") == 0) {
            use_test_mesh = 0;
        } else {
            grid_size = atoi(argv[1]);
            if (grid_size < 2) grid_size = 2;
            if (grid_size > 100) grid_size = 100;
        }
    }
    if (argc > 2) {
        num_partitions = atoi(argv[2]);
        if (num_partitions < 1) num_partitions = 1;
        if (num_partitions > 32) num_partitions = 32;
    }
    
    printf("Number of partitions: %d\n\n", num_partitions);
    
    // Load or create mesh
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
    
    // Partition the mesh
    Partition *partitions = NULL;
    int ret = partition_mesh_metis(mesh, num_partitions, &partitions);
    
    if (ret != 0 || !partitions) {
        fprintf(stderr, "Failed to partition mesh\n");
        mesh_destroy(mesh);
        return 1;
    }
    
    // Print summary statistics
    printf("\n=== Partition Summary ===\n");
    
    int total_boundary_nodes = 0;
    int total_ghost_nodes = 0;
    int total_neighbors = 0;
    
    for (int i = 0; i < num_partitions; i++) {
        total_boundary_nodes += partitions[i].num_boundary_nodes;
        total_ghost_nodes += partitions[i].num_ghost_nodes;
        total_neighbors += partitions[i].num_neighbors;
    }
    
    printf("Total boundary nodes: %d\n", total_boundary_nodes);
    printf("Total ghost nodes: %d\n", total_ghost_nodes);
    printf("Average neighbors per partition: %.1f\n", 
           (double)total_neighbors / num_partitions);
    
    // Calculate load balance
    int min_nodes = partitions[0].num_owned_nodes;
    int max_nodes = partitions[0].num_owned_nodes;
    for (int i = 1; i < num_partitions; i++) {
        if (partitions[i].num_owned_nodes < min_nodes) {
            min_nodes = partitions[i].num_owned_nodes;
        }
        if (partitions[i].num_owned_nodes > max_nodes) {
            max_nodes = partitions[i].num_owned_nodes;
        }
    }
    
    printf("Load balance (nodes): min=%d, max=%d, ratio=%.2f\n",
           min_nodes, max_nodes, (double)max_nodes / min_nodes);
    
    // Show communication pattern
    printf("\n=== Communication Pattern ===\n");
    printf("Partition neighbors and shared boundary nodes:\n");
    for (int i = 0; i < num_partitions; i++) {
        printf("  P%d -> ", i);
        for (int j = 0; j < partitions[i].num_neighbors; j++) {
            printf("P%d(%d) ", 
                   partitions[i].neighbor_ranks[j],
                   partitions[i].num_shared_nodes_per_neighbor[j]);
        }
        printf("\n");
    }
    
    printf("\n=================================================\n");
    printf("Phase 2 complete: Mesh partitioned successfully!\n");
    printf("=================================================\n");
    printf("\nNext: Halo construction for communication patterns\n");
    
    // Cleanup
    partitions_destroy(partitions, num_partitions);
    mesh_destroy(mesh);
    
    return 0;
}
