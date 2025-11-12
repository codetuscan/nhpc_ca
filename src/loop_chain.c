#include "loop_chain.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    const LCDataset *dataset;
    int last_write_depth;
    int seen_write;
} DatasetState;

static DatasetState* find_or_create_state(DatasetState **states, int *count, int *capacity,
                                          const LCDataset *dataset) {
    for (int i = 0; i < *count; i++) {
        if ((*states)[i].dataset == dataset) {
            return &(*states)[i];
        }
    }
    if (*count == *capacity) {
        int new_cap = (*capacity == 0) ? 8 : (*capacity * 2);
        DatasetState *new_states = (DatasetState*)realloc(*states, new_cap * sizeof(DatasetState));
        if (!new_states) {
            return NULL;
        }
        *states = new_states;
        *capacity = new_cap;
    }
    DatasetState *state = &(*states)[*count];
    state->dataset = dataset;
    state->last_write_depth = 0;
    state->seen_write = 0;
    (*count)++;
    return state;
}

LCLoopChain* loop_chain_create(int num_loops) {
    if (num_loops <= 0) {
        return NULL;
    }
    LCLoopChain *chain = (LCLoopChain*)calloc(1, sizeof(LCLoopChain));
    if (!chain) {
        return NULL;
    }
    chain->num_loops = num_loops;
    chain->loops = (LCLoop*)calloc(num_loops, sizeof(LCLoop));
    if (!chain->loops) {
        free(chain);
        return NULL;
    }
    return chain;
}

void loop_chain_destroy(LCLoopChain *chain) {
    if (!chain) return;
    if (chain->loops) {
        for (int i = 0; i < chain->num_loops; i++) {
            free(chain->loops[i].accesses);
        }
        free(chain->loops);
    }
    free(chain);
}

int loop_chain_init_loop(LCLoopChain *chain, int index,
                         const char *name, LCSet iterate_set, int num_accesses) {
    if (!chain || index < 0 || index >= chain->num_loops || num_accesses < 0) {
        return -1;
    }
    LCLoop *loop = &chain->loops[index];
    loop->name = name;
    loop->iterate_set = iterate_set;
    loop->num_accesses = num_accesses;
    if (num_accesses > 0) {
        loop->accesses = (LCLoopAccess*)calloc(num_accesses, sizeof(LCLoopAccess));
        if (!loop->accesses) {
            return -1;
        }
    } else {
        loop->accesses = NULL;
    }
    return 0;
}

int loop_chain_set_access(LCLoopChain *chain, int loop_index, int access_index,
                          const LCDataset *dataset, LCAccessMode mode,
                          int map_depth, const char *description) {
    if (!chain || !dataset) {
        return -1;
    }
    if (loop_index < 0 || loop_index >= chain->num_loops) {
        return -1;
    }
    LCLoop *loop = &chain->loops[loop_index];
    if (access_index < 0 || access_index >= loop->num_accesses) {
        return -1;
    }
    if (map_depth < 0) {
        map_depth = 0;
    }
    LCLoopAccess *acc = &loop->accesses[access_index];
    acc->dataset = dataset;
    acc->mode = mode;
    acc->map_depth = map_depth;
    acc->description = description;
    return 0;
}

LCChainAnalysis loop_chain_analyze(const LCLoopChain *chain) {
    LCChainAnalysis result;
    memset(&result, 0, sizeof(result));

    if (!chain || chain->num_loops <= 0) {
        return result;
    }

    result.num_loops = chain->num_loops;
    result.required_halo_depth = 0;
    result.max_map_depth = 0;
    result.depth_after_loop = (int*)calloc(chain->num_loops, sizeof(int));

    DatasetState *states = NULL;
    int state_count = 0;
    int state_capacity = 0;

    for (int loop_idx = 0; loop_idx < chain->num_loops; loop_idx++) {
        const LCLoop *loop = &chain->loops[loop_idx];
        int loop_required = result.required_halo_depth;

        for (int access_idx = 0; access_idx < loop->num_accesses; access_idx++) {
            const LCLoopAccess *acc = &loop->accesses[access_idx];
            if (!acc->dataset) {
                continue;
            }

            if (acc->map_depth > result.max_map_depth) {
                result.max_map_depth = acc->map_depth;
            }

            DatasetState *state = find_or_create_state(&states, &state_count, &state_capacity, acc->dataset);
            if (!state) {
                continue; // Allocation failure; skip gracefully
            }

            int read_component = (acc->mode == LC_ACCESS_READ || acc->mode == LC_ACCESS_RW);
            int write_component = (acc->mode == LC_ACCESS_WRITE || acc->mode == LC_ACCESS_RW || acc->mode == LC_ACCESS_INC);

            if (read_component) {
                int base_depth = state->seen_write ? state->last_write_depth : 0;
                int needed = base_depth + acc->map_depth;
                if (needed > result.required_halo_depth) {
                    result.required_halo_depth = needed;
                }
                if (needed > loop_required) {
                    loop_required = needed;
                }
            }

            if (write_component) {
                state->last_write_depth = acc->map_depth;
                state->seen_write = 1;
            }
        }

        result.depth_after_loop[loop_idx] = loop_required;
    }

    free(states);
    return result;
}

void loop_chain_analysis_destroy(LCChainAnalysis *analysis) {
    if (!analysis) return;
    free(analysis->depth_after_loop);
    analysis->depth_after_loop = NULL;
    analysis->num_loops = 0;
    analysis->required_halo_depth = 0;
    analysis->max_map_depth = 0;
}

const char* lc_set_to_string(LCSet set) {
    switch (set) {
        case LC_SET_NODES: return "nodes";
        case LC_SET_EDGES: return "edges";
        case LC_SET_CELLS: return "cells";
        default: return "unknown";
    }
}

const char* lc_access_to_string(LCAccessMode mode) {
    switch (mode) {
        case LC_ACCESS_READ: return "READ";
        case LC_ACCESS_WRITE: return "WRITE";
        case LC_ACCESS_RW: return "RW";
        case LC_ACCESS_INC: return "INC";
        default: return "UNK";
    }
}
