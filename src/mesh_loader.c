#include "mesh_loader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <hdf5.h>

int read_hdf5_dataset_int(const char *filename, const char *dataset_name, 
                          int **data, int *size) {
    hid_t file_id, dataset_id, dataspace_id;
    herr_t status;
    hsize_t dims[2];
    
    // Open file
    file_id = H5Fopen(filename, H5F_ACC_RDONLY, H5P_DEFAULT);
    if (file_id < 0) {
        fprintf(stderr, "Error: Cannot open HDF5 file: %s\n", filename);
        return -1;
    }
    
    // Open dataset
    dataset_id = H5Dopen(file_id, dataset_name, H5P_DEFAULT);
    if (dataset_id < 0) {
        fprintf(stderr, "Warning: Dataset %s not found in %s\n", dataset_name, filename);
        H5Fclose(file_id);
        return -1;
    }
    
    // Get dataspace
    dataspace_id = H5Dget_space(dataset_id);
    int ndims = H5Sget_simple_extent_ndims(dataspace_id);
    H5Sget_simple_extent_dims(dataspace_id, dims, NULL);
    
    // Calculate total size
    *size = 1;
    for (int i = 0; i < ndims; i++) {
        *size *= dims[i];
    }
    
    // Allocate and read data
    *data = (int*)malloc(*size * sizeof(int));
    status = H5Dread(dataset_id, H5T_NATIVE_INT, H5S_ALL, H5S_ALL, H5P_DEFAULT, *data);
    
    // Cleanup
    H5Sclose(dataspace_id);
    H5Dclose(dataset_id);
    H5Fclose(file_id);
    
    return (status < 0) ? -1 : 0;
}

int read_hdf5_dataset_double(const char *filename, const char *dataset_name, 
                             double **data, int *size) {
    hid_t file_id, dataset_id, dataspace_id;
    herr_t status;
    hsize_t dims[2];
    
    // Open file
    file_id = H5Fopen(filename, H5F_ACC_RDONLY, H5P_DEFAULT);
    if (file_id < 0) {
        fprintf(stderr, "Error: Cannot open HDF5 file: %s\n", filename);
        return -1;
    }
    
    // Open dataset
    dataset_id = H5Dopen(file_id, dataset_name, H5P_DEFAULT);
    if (dataset_id < 0) {
        fprintf(stderr, "Warning: Dataset %s not found in %s\n", dataset_name, filename);
        H5Fclose(file_id);
        return -1;
    }
    
    // Get dataspace
    dataspace_id = H5Dget_space(dataset_id);
    int ndims = H5Sget_simple_extent_ndims(dataspace_id);
    H5Sget_simple_extent_dims(dataspace_id, dims, NULL);
    
    // Calculate total size
    *size = 1;
    for (int i = 0; i < ndims; i++) {
        *size *= dims[i];
    }
    
    // Allocate and read data
    *data = (double*)malloc(*size * sizeof(double));
    status = H5Dread(dataset_id, H5T_NATIVE_DOUBLE, H5S_ALL, H5S_ALL, H5P_DEFAULT, *data);
    
    // Cleanup
    H5Sclose(dataspace_id);
    H5Dclose(dataset_id);
    H5Fclose(file_id);
    
    return (status < 0) ? -1 : 0;
}

Mesh* load_mesh_hdf5(const char *filename) {
    printf("Loading mesh from HDF5: %s\n", filename);
    
    hid_t file_id = H5Fopen(filename, H5F_ACC_RDONLY, H5P_DEFAULT);
    if (file_id < 0) {
        fprintf(stderr, "Error: Cannot open HDF5 file: %s\n", filename);
        return NULL;
    }
    
    // Read OP2 format HDF5 file
    // Expected datasets:
    //   - node_coordinates: double array [num_nodes * 3]
    //   - edge-->node: int array [num_edges * 2]
    //   - Optional: cell data, boundary data
    
    int num_nodes = 0, num_edges = 0, num_cells = 0;
    
    // Read node coordinates
    double *coords = NULL;
    int coords_size;
    if (read_hdf5_dataset_double(filename, "node_coordinates", &coords, &coords_size) == 0) {
        num_nodes = coords_size / 3;  // 3D coordinates
        printf("  Found %d nodes\n", num_nodes);
    } else if (read_hdf5_dataset_double(filename, "coordinates", &coords, &coords_size) == 0) {
        num_nodes = coords_size / 3;
        printf("  Found %d nodes\n", num_nodes);
    } else {
        fprintf(stderr, "Error: Could not read node coordinates from HDF5 file\n");
        H5Fclose(file_id);
        return NULL;
    }
    
    // Read edge connectivity (edge-->node in OP2 format)
    int *edge_data = NULL;
    int edge_size;
    if (read_hdf5_dataset_int(filename, "edge-->node", &edge_data, &edge_size) == 0) {
        num_edges = edge_size / 2;  // Each edge connects 2 nodes
        printf("  Found %d edges\n", num_edges);
    } else if (read_hdf5_dataset_int(filename, "edge", &edge_data, &edge_size) == 0) {
        num_edges = edge_size / 2;
        printf("  Found %d edges\n", num_edges);
    } else {
        printf("  No edge data found (will skip edges)\n");
        num_edges = 0;
    }
    
    // Try reading cell connectivity (optional in some OP2 meshes)
    int *cell_data = NULL;
    int cell_size;
    int nodes_per_cell = 4;  // Default for tetrahedral mesh
    
    if (read_hdf5_dataset_int(filename, "cell-->node", &cell_data, &cell_size) == 0) {
        num_cells = cell_size / nodes_per_cell;
        printf("  Found %d cells\n", num_cells);
    } else if (read_hdf5_dataset_int(filename, "cell", &cell_data, &cell_size) == 0) {
        num_cells = cell_size / nodes_per_cell;
        printf("  Found %d cells\n", num_cells);
    } else {
        printf("  No cell data found (edge-based mesh)\n");
        num_cells = 0;
    }
    
    H5Fclose(file_id);
    
    // Create mesh structure
    Mesh *mesh = mesh_create(num_nodes, num_edges, num_cells);
    if (!mesh) {
        free(coords);
        free(edge_data);
        free(cell_data);
        return NULL;
    }
    
    // Populate nodes
    if (coords) {
        for (int i = 0; i < num_nodes; i++) {
            mesh->nodes[i].id = i;
            mesh->nodes[i].coords[0] = coords[i * 3];
            mesh->nodes[i].coords[1] = coords[i * 3 + 1];
            mesh->nodes[i].coords[2] = coords[i * 3 + 2];
        }
        free(coords);
    }
    
    // Populate edges
    if (edge_data) {
        for (int i = 0; i < num_edges; i++) {
            mesh->edges[i].id = i;
            mesh->edges[i].nodes[0] = edge_data[i * 2];
            mesh->edges[i].nodes[1] = edge_data[i * 2 + 1];
        }
        free(edge_data);
    }
    
    // Populate cells
    if (cell_data) {
        for (int i = 0; i < num_cells; i++) {
            mesh->cells[i].id = i;
            mesh->cells[i].num_nodes = nodes_per_cell;
            mesh->cells[i].nodes = (int*)malloc(nodes_per_cell * sizeof(int));
            for (int j = 0; j < nodes_per_cell; j++) {
                mesh->cells[i].nodes[j] = cell_data[i * nodes_per_cell + j];
            }
            // Edge connectivity will be built later
            mesh->cells[i].num_edges = 0;
            mesh->cells[i].edges = NULL;
        }
        free(cell_data);
    }
    
    // Build connectivity and calculate bounds
    if (num_edges > 0 || num_cells > 0) {
        mesh_build_connectivity(mesh);
    }
    mesh_calculate_bounds(mesh);
    
    printf("Mesh loaded successfully!\n");
    return mesh;
}

Mesh* load_mesh_su2(const char *filename) {
    printf("Loading mesh from SU2 format: %s\n", filename);
    
    FILE *fp = fopen(filename, "r");
    if (!fp) {
        fprintf(stderr, "Error: Cannot open SU2 file: %s\n", filename);
        return NULL;
    }
    
    int num_nodes = 0, num_edges = 0, num_cells = 0;
    int ndims = 3;
    char line[256];
    
    // Parse SU2 format
    while (fgets(line, sizeof(line), fp)) {
        if (strncmp(line, "NDIME=", 6) == 0) {
            sscanf(line + 6, "%d", &ndims);
        } else if (strncmp(line, "NELEM=", 6) == 0) {
            sscanf(line + 6, "%d", &num_cells);
            break;
        }
    }
    
    // Read elements (cells)
    int *cell_types = NULL;
    int **cell_nodes_temp = NULL;
    
    if (num_cells > 0) {
        cell_types = (int*)malloc(num_cells * sizeof(int));
        cell_nodes_temp = (int**)malloc(num_cells * sizeof(int*));
        
        for (int i = 0; i < num_cells; i++) {
            int elem_type, n0, n1, n2, n3, elem_id;
            if (fgets(line, sizeof(line), fp)) {
                // SU2 element types: 5=triangle, 9=quad, 10=tet, 12=hex
                int items = sscanf(line, "%d %d %d %d %d %d", 
                                  &elem_type, &n0, &n1, &n2, &n3, &elem_id);
                
                cell_types[i] = elem_type;
                
                if (elem_type == 5) {  // Triangle
                    cell_nodes_temp[i] = (int*)malloc(3 * sizeof(int));
                    cell_nodes_temp[i][0] = n0;
                    cell_nodes_temp[i][1] = n1;
                    cell_nodes_temp[i][2] = n2;
                } else if (elem_type == 9) {  // Quad
                    cell_nodes_temp[i] = (int*)malloc(4 * sizeof(int));
                    cell_nodes_temp[i][0] = n0;
                    cell_nodes_temp[i][1] = n1;
                    cell_nodes_temp[i][2] = n2;
                    cell_nodes_temp[i][3] = n3;
                }
            }
        }
    }
    
    // Read points (nodes)
    while (fgets(line, sizeof(line), fp)) {
        if (strncmp(line, "NPOIN=", 6) == 0) {
            sscanf(line + 6, "%d", &num_nodes);
            break;
        }
    }
    
    // Create mesh
    Mesh *mesh = mesh_create(num_nodes, 0, num_cells);
    if (!mesh) {
        fclose(fp);
        return NULL;
    }
    
    // Read node coordinates
    for (int i = 0; i < num_nodes; i++) {
        double x, y, z = 0.0;
        int node_id;
        if (fgets(line, sizeof(line), fp)) {
            if (ndims == 2) {
                sscanf(line, "%lf %lf %d", &x, &y, &node_id);
            } else {
                sscanf(line, "%lf %lf %lf %d", &x, &y, &z, &node_id);
            }
            mesh->nodes[i].id = node_id;
            mesh->nodes[i].coords[0] = x;
            mesh->nodes[i].coords[1] = y;
            mesh->nodes[i].coords[2] = z;
        }
    }
    
    // Populate cells
    for (int i = 0; i < num_cells; i++) {
        mesh->cells[i].id = i;
        if (cell_types[i] == 5) {  // Triangle
            mesh->cells[i].num_nodes = 3;
        } else if (cell_types[i] == 9) {  // Quad
            mesh->cells[i].num_nodes = 4;
        }
        mesh->cells[i].nodes = cell_nodes_temp[i];
        mesh->cells[i].num_edges = 0;
        mesh->cells[i].edges = NULL;
    }
    
    free(cell_types);
    free(cell_nodes_temp);
    fclose(fp);
    
    mesh_calculate_bounds(mesh);
    printf("SU2 mesh loaded successfully!\n");
    
    return mesh;
}

int save_mesh_hdf5(const Mesh *mesh, const char *filename) {
    // TODO: Implement HDF5 mesh saving
    printf("Saving mesh to HDF5: %s (not yet implemented)\n", filename);
    return -1;
}
