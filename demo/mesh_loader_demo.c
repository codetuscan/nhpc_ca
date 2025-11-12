#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mesh.h"
#include "mesh_loader.h"

int main(int argc, char **argv) {
    printf("=================================================\n");
    printf("  MPI_OP2 Communication-Avoiding Demo\n");
    printf("  Phase 1: Mesh Loading\n");
    printf("=================================================\n\n");
    
    const char *mesh_file = "data/m6wing.h5";
    
    // Check if user provided a mesh file
    if (argc > 1) {
        mesh_file = argv[1];
    }
    
    printf("Attempting to load mesh file: %s\n\n", mesh_file);
    
    // Determine file type from extension
    Mesh *mesh = NULL;
    const char *ext = strrchr(mesh_file, '.');
    
    if (ext && strcmp(ext, ".h5") == 0) {
        mesh = load_mesh_hdf5(mesh_file);
    } else if (ext && strcmp(ext, ".su2") == 0) {
        mesh = load_mesh_su2(mesh_file);
    } else {
        fprintf(stderr, "Error: Unknown file extension. Use .h5 or .su2\n");
        return 1;
    }
    
    if (!mesh) {
        fprintf(stderr, "Failed to load mesh. Creating a simple test mesh instead.\n\n");
        
        // Create a simple tetrahedral mesh for testing
        mesh = mesh_create(8, 12, 6);
        if (!mesh) {
            fprintf(stderr, "Error: Failed to create test mesh\n");
            return 1;
        }
        
        printf("Creating simple 2x2x2 cube mesh for testing...\n");
        
        // Create a simple cube: 8 vertices, 12 edges, 6 quads (simplified)
        // Vertices of a unit cube
        double vertices[8][3] = {
            {0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0},
            {0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}
        };
        
        for (int i = 0; i < 8; i++) {
            mesh->nodes[i].id = i;
            mesh->nodes[i].coords[0] = vertices[i][0];
            mesh->nodes[i].coords[1] = vertices[i][1];
            mesh->nodes[i].coords[2] = vertices[i][2];
        }
        
        // Create edges (12 edges of a cube)
        int edge_list[12][2] = {
            {0, 1}, {1, 2}, {2, 3}, {3, 0},  // bottom face
            {4, 5}, {5, 6}, {6, 7}, {7, 4},  // top face
            {0, 4}, {1, 5}, {2, 6}, {3, 7}   // vertical edges
        };
        
        for (int i = 0; i < 12; i++) {
            mesh->edges[i].id = i;
            mesh->edges[i].nodes[0] = edge_list[i][0];
            mesh->edges[i].nodes[1] = edge_list[i][1];
        }
        
        // Create 6 quad faces
        int face_list[6][4] = {
            {0, 1, 2, 3},  // bottom
            {4, 5, 6, 7},  // top
            {0, 1, 5, 4},  // front
            {2, 3, 7, 6},  // back
            {0, 3, 7, 4},  // left
            {1, 2, 6, 5}   // right
        };
        
        for (int i = 0; i < 6; i++) {
            mesh->cells[i].id = i;
            mesh->cells[i].num_nodes = 4;
            mesh->cells[i].nodes = (int*)malloc(4 * sizeof(int));
            for (int j = 0; j < 4; j++) {
                mesh->cells[i].nodes[j] = face_list[i][j];
            }
            mesh->cells[i].num_edges = 4;
            mesh->cells[i].edges = (int*)malloc(4 * sizeof(int));
            // Simplified edge assignment
            for (int j = 0; j < 4; j++) {
                mesh->cells[i].edges[j] = i * 2 + j / 2;
            }
        }
        
        mesh_build_connectivity(mesh);
        mesh_calculate_bounds(mesh);
    }
    
    // Print mesh information
    mesh_print_info(mesh);
    
    // Demonstrate connectivity
    printf("Sample connectivity information:\n");
    if (mesh->num_nodes > 0 && mesh->conn.node_edge_counts) {
        int sample_node = 0;
        printf("  Node %d is connected to %d edges: ", 
               sample_node, mesh->conn.node_edge_counts[sample_node]);
        for (int i = 0; i < mesh->conn.node_edge_counts[sample_node]; i++) {
            printf("%d ", mesh->conn.node_to_edges[sample_node][i]);
        }
        printf("\n");
    }
    
    if (mesh->num_edges > 0 && mesh->conn.edge_cell_counts) {
        int sample_edge = 0;
        printf("  Edge %d is shared by %d cells: ", 
               sample_edge, mesh->conn.edge_cell_counts[sample_edge]);
        for (int i = 0; i < mesh->conn.edge_cell_counts[sample_edge]; i++) {
            printf("%d ", mesh->conn.edge_to_cells[sample_edge][i]);
        }
        printf("\n");
    }
    
    printf("\n=================================================\n");
    printf("Phase 1 complete: Mesh loaded successfully!\n");
    printf("=================================================\n");
    
    // Cleanup
    mesh_destroy(mesh);
    
    return 0;
}
