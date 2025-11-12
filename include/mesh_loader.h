#ifndef MESH_LOADER_H
#define MESH_LOADER_H

#include "mesh.h"

/**
 * Load mesh from HDF5 file
 * Supports OP2 HDF5 format with datasets for nodes, edges, cells
 */
Mesh* load_mesh_hdf5(const char *filename);

/**
 * Load mesh from SU2 format (text-based CFD mesh format)
 */
Mesh* load_mesh_su2(const char *filename);

/**
 * Save mesh to HDF5 file
 */
int save_mesh_hdf5(const Mesh *mesh, const char *filename);

/**
 * Read specific dataset from HDF5 file
 */
int read_hdf5_dataset_int(const char *filename, const char *dataset_name, 
                          int **data, int *size);
int read_hdf5_dataset_double(const char *filename, const char *dataset_name, 
                             double **data, int *size);

#endif // MESH_LOADER_H
