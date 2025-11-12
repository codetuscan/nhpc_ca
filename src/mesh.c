#include "mesh.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

Mesh* mesh_create(int num_nodes, int num_edges, int num_cells) {
    Mesh *mesh = (Mesh*)malloc(sizeof(Mesh));
    if (!mesh) {
        fprintf(stderr, "Error: Failed to allocate mesh\n");
        return NULL;
    }
    
    mesh->num_nodes = num_nodes;
    mesh->num_edges = num_edges;
    mesh->num_cells = num_cells;
    
    // Allocate nodes
    mesh->nodes = (Node*)calloc(num_nodes, sizeof(Node));
    if (!mesh->nodes && num_nodes > 0) {
        free(mesh);
        return NULL;
    }
    
    // Allocate edges
    mesh->edges = (Edge*)calloc(num_edges, sizeof(Edge));
    if (!mesh->edges && num_edges > 0) {
        free(mesh->nodes);
        free(mesh);
        return NULL;
    }
    
    // Allocate cells
    mesh->cells = (Cell*)calloc(num_cells, sizeof(Cell));
    if (!mesh->cells && num_cells > 0) {
        free(mesh->edges);
        free(mesh->nodes);
        free(mesh);
        return NULL;
    }
    
    // Initialize connectivity to NULL
    memset(&mesh->conn, 0, sizeof(Connectivity));
    
    // Initialize bounds
    for (int i = 0; i < 6; i++) {
        mesh->bounds[i] = 0.0;
    }
    
    return mesh;
}

void mesh_destroy(Mesh *mesh) {
    if (!mesh) return;
    
    // Free cells
    if (mesh->cells) {
        for (int i = 0; i < mesh->num_cells; i++) {
            if (mesh->cells[i].nodes) free(mesh->cells[i].nodes);
            if (mesh->cells[i].edges) free(mesh->cells[i].edges);
        }
        free(mesh->cells);
    }
    
    // Free edges
    if (mesh->edges) free(mesh->edges);
    
    // Free nodes
    if (mesh->nodes) free(mesh->nodes);
    
    // Free connectivity
    if (mesh->conn.node_to_edges) {
        for (int i = 0; i < mesh->num_nodes; i++) {
            if (mesh->conn.node_to_edges[i]) free(mesh->conn.node_to_edges[i]);
        }
        free(mesh->conn.node_to_edges);
    }
    if (mesh->conn.node_edge_counts) free(mesh->conn.node_edge_counts);
    
    if (mesh->conn.edge_to_cells) {
        for (int i = 0; i < mesh->num_edges; i++) {
            if (mesh->conn.edge_to_cells[i]) free(mesh->conn.edge_to_cells[i]);
        }
        free(mesh->conn.edge_to_cells);
    }
    if (mesh->conn.edge_cell_counts) free(mesh->conn.edge_cell_counts);
    
    if (mesh->conn.node_to_cells) {
        for (int i = 0; i < mesh->num_nodes; i++) {
            if (mesh->conn.node_to_cells[i]) free(mesh->conn.node_to_cells[i]);
        }
        free(mesh->conn.node_to_cells);
    }
    if (mesh->conn.node_cell_counts) free(mesh->conn.node_cell_counts);
    
    free(mesh);
}

void mesh_build_connectivity(Mesh *mesh) {
    if (!mesh) return;
    
    printf("Building mesh connectivity...\n");
    
    // Allocate node-to-edge connectivity
    mesh->conn.node_edge_counts = (int*)calloc(mesh->num_nodes, sizeof(int));
    mesh->conn.node_to_edges = (int**)calloc(mesh->num_nodes, sizeof(int*));
    
    // First pass: count edges per node
    for (int i = 0; i < mesh->num_edges; i++) {
        mesh->conn.node_edge_counts[mesh->edges[i].nodes[0]]++;
        mesh->conn.node_edge_counts[mesh->edges[i].nodes[1]]++;
    }
    
    // Allocate arrays for each node
    for (int i = 0; i < mesh->num_nodes; i++) {
        if (mesh->conn.node_edge_counts[i] > 0) {
            mesh->conn.node_to_edges[i] = (int*)malloc(mesh->conn.node_edge_counts[i] * sizeof(int));
        }
    }
    
    // Second pass: populate node-to-edge connectivity
    int *node_edge_idx = (int*)calloc(mesh->num_nodes, sizeof(int));
    for (int i = 0; i < mesh->num_edges; i++) {
        int n0 = mesh->edges[i].nodes[0];
        int n1 = mesh->edges[i].nodes[1];
        mesh->conn.node_to_edges[n0][node_edge_idx[n0]++] = i;
        mesh->conn.node_to_edges[n1][node_edge_idx[n1]++] = i;
    }
    free(node_edge_idx);
    
    // Allocate edge-to-cell connectivity
    mesh->conn.edge_cell_counts = (int*)calloc(mesh->num_edges, sizeof(int));
    mesh->conn.edge_to_cells = (int**)calloc(mesh->num_edges, sizeof(int*));
    
    // First pass: count cells per edge
    for (int i = 0; i < mesh->num_cells; i++) {
        for (int j = 0; j < mesh->cells[i].num_edges; j++) {
            int edge_id = mesh->cells[i].edges[j];
            if (edge_id >= 0 && edge_id < mesh->num_edges) {
                mesh->conn.edge_cell_counts[edge_id]++;
            }
        }
    }
    
    // Allocate arrays for each edge (typically 1-2 cells per edge)
    for (int i = 0; i < mesh->num_edges; i++) {
        if (mesh->conn.edge_cell_counts[i] > 0) {
            mesh->conn.edge_to_cells[i] = (int*)malloc(mesh->conn.edge_cell_counts[i] * sizeof(int));
        }
    }
    
    // Second pass: populate edge-to-cell connectivity
    int *edge_cell_idx = (int*)calloc(mesh->num_edges, sizeof(int));
    for (int i = 0; i < mesh->num_cells; i++) {
        for (int j = 0; j < mesh->cells[i].num_edges; j++) {
            int edge_id = mesh->cells[i].edges[j];
            if (edge_id >= 0 && edge_id < mesh->num_edges) {
                mesh->conn.edge_to_cells[edge_id][edge_cell_idx[edge_id]++] = i;
            }
        }
    }
    free(edge_cell_idx);
    
    // Build node-to-cell connectivity
    mesh->conn.node_cell_counts = (int*)calloc(mesh->num_nodes, sizeof(int));
    mesh->conn.node_to_cells = (int**)calloc(mesh->num_nodes, sizeof(int*));
    
    // Count cells per node
    for (int i = 0; i < mesh->num_cells; i++) {
        for (int j = 0; j < mesh->cells[i].num_nodes; j++) {
            int node_id = mesh->cells[i].nodes[j];
            if (node_id >= 0 && node_id < mesh->num_nodes) {
                mesh->conn.node_cell_counts[node_id]++;
            }
        }
    }
    
    // Allocate arrays
    for (int i = 0; i < mesh->num_nodes; i++) {
        if (mesh->conn.node_cell_counts[i] > 0) {
            mesh->conn.node_to_cells[i] = (int*)malloc(mesh->conn.node_cell_counts[i] * sizeof(int));
        }
    }
    
    // Populate node-to-cell connectivity
    int *node_cell_idx = (int*)calloc(mesh->num_nodes, sizeof(int));
    for (int i = 0; i < mesh->num_cells; i++) {
        for (int j = 0; j < mesh->cells[i].num_nodes; j++) {
            int node_id = mesh->cells[i].nodes[j];
            if (node_id >= 0 && node_id < mesh->num_nodes) {
                mesh->conn.node_to_cells[node_id][node_cell_idx[node_id]++] = i;
            }
        }
    }
    free(node_cell_idx);
    
    printf("Connectivity built successfully.\n");
}

void mesh_calculate_bounds(Mesh *mesh) {
    if (!mesh || mesh->num_nodes == 0) return;
    
    // Initialize with first node
    mesh->bounds[0] = mesh->bounds[1] = mesh->nodes[0].coords[0];
    mesh->bounds[2] = mesh->bounds[3] = mesh->nodes[0].coords[1];
    mesh->bounds[4] = mesh->bounds[5] = mesh->nodes[0].coords[2];
    
    // Find min/max
    for (int i = 1; i < mesh->num_nodes; i++) {
        for (int d = 0; d < 3; d++) {
            double val = mesh->nodes[i].coords[d];
            if (val < mesh->bounds[2*d]) mesh->bounds[2*d] = val;
            if (val > mesh->bounds[2*d+1]) mesh->bounds[2*d+1] = val;
        }
    }
}

void mesh_print_info(const Mesh *mesh) {
    if (!mesh) {
        printf("Mesh is NULL\n");
        return;
    }
    
    printf("\n========== Mesh Information ==========\n");
    printf("Nodes:  %d\n", mesh->num_nodes);
    printf("Edges:  %d\n", mesh->num_edges);
    printf("Cells:  %d\n", mesh->num_cells);
    
    printf("\nBounds:\n");
    printf("  X: [%.6f, %.6f]\n", mesh->bounds[0], mesh->bounds[1]);
    printf("  Y: [%.6f, %.6f]\n", mesh->bounds[2], mesh->bounds[3]);
    printf("  Z: [%.6f, %.6f]\n", mesh->bounds[4], mesh->bounds[5]);
    
    if (mesh->conn.node_edge_counts) {
        int total_node_edges = 0;
        for (int i = 0; i < mesh->num_nodes; i++) {
            total_node_edges += mesh->conn.node_edge_counts[i];
        }
        printf("\nConnectivity:\n");
        printf("  Avg edges per node: %.2f\n", (double)total_node_edges / mesh->num_nodes);
    }
    
    if (mesh->conn.edge_cell_counts) {
        int total_edge_cells = 0;
        for (int i = 0; i < mesh->num_edges; i++) {
            total_edge_cells += mesh->conn.edge_cell_counts[i];
        }
        printf("  Avg cells per edge: %.2f\n", (double)total_edge_cells / mesh->num_edges);
    }
    
    printf("======================================\n\n");
}
