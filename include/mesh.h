#ifndef MESH_H
#define MESH_H

#include <stddef.h>

/**
 * Node structure representing a mesh vertex
 */
typedef struct {
    int id;
    double coords[3];  // x, y, z coordinates
} Node;

/**
 * Edge structure connecting two nodes
 */
typedef struct {
    int id;
    int nodes[2];      // indices of connecting nodes
} Edge;

/**
 * Cell (element) structure
 */
typedef struct {
    int id;
    int num_nodes;
    int *nodes;        // array of node indices
    int num_edges;
    int *edges;        // array of edge indices
} Cell;

/**
 * Connectivity maps for mesh topology
 */
typedef struct {
    // Node-to-edge connectivity
    int **node_to_edges;      // node_to_edges[i] = array of edge indices
    int *node_edge_counts;    // number of edges per node
    
    // Edge-to-cell connectivity
    int **edge_to_cells;      // edge_to_cells[i] = array of cell indices
    int *edge_cell_counts;    // number of cells per edge
    
    // Node-to-cell connectivity (for some operations)
    int **node_to_cells;
    int *node_cell_counts;
} Connectivity;

/**
 * Complete mesh structure
 */
typedef struct {
    int num_nodes;
    int num_edges;
    int num_cells;
    
    Node *nodes;
    Edge *edges;
    Cell *cells;
    
    Connectivity conn;
    
    // Mesh bounds for visualization
    double bounds[6];  // xmin, xmax, ymin, ymax, zmin, zmax
} Mesh;

/**
 * Allocate and initialize a new mesh
 */
Mesh* mesh_create(int num_nodes, int num_edges, int num_cells);

/**
 * Free mesh memory
 */
void mesh_destroy(Mesh *mesh);

/**
 * Build connectivity maps from mesh topology
 */
void mesh_build_connectivity(Mesh *mesh);

/**
 * Print mesh statistics
 */
void mesh_print_info(const Mesh *mesh);

/**
 * Calculate mesh bounds
 */
void mesh_calculate_bounds(Mesh *mesh);

#endif // MESH_H
