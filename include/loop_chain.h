#ifndef LOOP_CHAIN_H
#define LOOP_CHAIN_H

#include <stdio.h>

/**
 * Supported mesh sets for loop iteration and data location.
 */
typedef enum {
    LC_SET_NODES = 0,
    LC_SET_EDGES = 1,
    LC_SET_CELLS = 2
} LCSet;

/**
 * Access mode for datasets within a loop.
 */
typedef enum {
    LC_ACCESS_READ = 0,
    LC_ACCESS_WRITE = 1,
    LC_ACCESS_RW = 2,
    LC_ACCESS_INC = 3
} LCAccessMode;

/**
 * Dataset metadata used in dependency analysis.
 */
typedef struct {
    const char *name;      // Dataset name
    LCSet located_on;      // Set where dataset resides
} LCDataset;

/**
 * A single dataset access descriptor within a loop.
 */
typedef struct {
    const LCDataset *dataset; // Dataset being accessed
    LCAccessMode mode;        // Access mode
    int map_depth;            // Number of indirections (0=direct, 1=neighbor, ...)
    const char *description;  // Optional textual description (can be NULL)
} LCLoopAccess;

/**
 * Loop metadata and access list.
 */
typedef struct {
    const char *name;       // Kernel/loop name
    LCSet iterate_set;      // Set the loop iterates over
    int num_accesses;       // Number of dataset accesses
    LCLoopAccess *accesses; // Array of accesses
} LCLoop;

/**
 * Sequential loop-chain metadata.
 */
typedef struct {
    int num_loops;
    LCLoop *loops;
} LCLoopChain;

/**
 * Result of loop-chain dependency analysis.
 */
typedef struct {
    int num_loops;
    int required_halo_depth;    // Max halo depth needed for chain
    int max_map_depth;          // Max individual map depth encountered
    int *depth_after_loop;      // Cumulative halo depth requirement per loop (array len=num_loops)
} LCChainAnalysis;

/* Creation / destruction helpers */
LCLoopChain* loop_chain_create(int num_loops);
void loop_chain_destroy(LCLoopChain *chain);
int loop_chain_init_loop(LCLoopChain *chain, int index,
                         const char *name, LCSet iterate_set, int num_accesses);
int loop_chain_set_access(LCLoopChain *chain, int loop_index, int access_index,
                          const LCDataset *dataset, LCAccessMode mode,
                          int map_depth, const char *description);

/* Analysis */
LCChainAnalysis loop_chain_analyze(const LCLoopChain *chain);
void loop_chain_analysis_destroy(LCChainAnalysis *analysis);

/* Utility string helpers */
const char* lc_set_to_string(LCSet set);
const char* lc_access_to_string(LCAccessMode mode);

#endif // LOOP_CHAIN_H
