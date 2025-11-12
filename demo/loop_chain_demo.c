#include <stdio.h>
#include <stdlib.h>
#include "loop_chain.h"

static void print_loop(const LCLoop *loop) {
    printf("Loop %-12s over %-5s (accesses: %d)\n",
           loop->name ? loop->name : "<unnamed>",
           lc_set_to_string(loop->iterate_set),
           loop->num_accesses);
    for (int i = 0; i < loop->num_accesses; i++) {
        const LCLoopAccess *acc = &loop->accesses[i];
        printf("    %-4s %-12s map_depth=%d",
               lc_access_to_string(acc->mode),
               acc->dataset ? acc->dataset->name : "<null>",
               acc->map_depth);
        if (acc->description) {
            printf("  // %s", acc->description);
        }
        printf("\n");
    }
}

static void run_example_chain(const char *title, LCLoopChain *chain) {
    printf("=================================================\n");
    printf("%s\n", title);
    printf("=================================================\n");

    for (int i = 0; i < chain->num_loops; i++) {
        printf("Loop %d:\n", i + 1);
        print_loop(&chain->loops[i]);
        printf("\n");
    }

    LCChainAnalysis analysis = loop_chain_analyze(chain);

    printf("Required halo depth: %d\n", analysis.required_halo_depth);
    printf("Max individual map depth: %d\n", analysis.max_map_depth);
    printf("Depth requirement after each loop: ");
    for (int i = 0; i < analysis.num_loops; i++) {
        printf("%d ", analysis.depth_after_loop ? analysis.depth_after_loop[i] : 0);
    }
    printf("\n\n");

    loop_chain_analysis_destroy(&analysis);
}

int main(void) {
    printf("MPI_OP2 Communication-Avoiding Demo\n");
    printf("Phase 4: Loop-Chain Analysis\n\n");

    LCDataset q = { .name = "q", .located_on = LC_SET_NODES };
    LCDataset res = { .name = "res", .located_on = LC_SET_EDGES };

    /* Example 1: Chain from paper (update -> regflug -> ilsav -> periodicity) */
    LCLoopChain *chain1 = loop_chain_create(4);
    if (!chain1) {
        fprintf(stderr, "Failed to allocate loop chain\n");
        return 1;
    }

    loop_chain_init_loop(chain1, 0, "update_kernel", LC_SET_EDGES, 2);
    loop_chain_set_access(chain1, 0, 0, &q, LC_ACCESS_RW, 1, "Edge updates nodal flow");
    loop_chain_set_access(chain1, 0, 1, &res, LC_ACCESS_WRITE, 0, "Writes edge residual");

    loop_chain_init_loop(chain1, 1, "regflug", LC_SET_NODES, 1);
    loop_chain_set_access(chain1, 1, 0, &q, LC_ACCESS_READ, 0, "Reads updated flow");

    loop_chain_init_loop(chain1, 2, "ilsav", LC_SET_EDGES, 2);
    loop_chain_set_access(chain1, 2, 0, &res, LC_ACCESS_READ, 0, "Reads edge residual");
    loop_chain_set_access(chain1, 2, 1, &q, LC_ACCESS_READ, 1, "Edge needs neighboring q");

    loop_chain_init_loop(chain1, 3, "periodicity", LC_SET_NODES, 1);
    loop_chain_set_access(chain1, 3, 0, &q, LC_ACCESS_WRITE, 0, "Renormalises nodal q");

    run_example_chain("Example 1: Four-loop chain (expected halo depth 2)", chain1);

    /* Example 2: Deeper dependency with two consecutive mapped reads */
    LCLoopChain *chain2 = loop_chain_create(3);
    loop_chain_init_loop(chain2, 0, "edge_flux", LC_SET_EDGES, 1);
    loop_chain_set_access(chain2, 0, 0, &q, LC_ACCESS_RW, 1, "Edge increments nodal q");

    loop_chain_init_loop(chain2, 1, "cell_accumulate", LC_SET_CELLS, 1);
    loop_chain_set_access(chain2, 1, 0, &q, LC_ACCESS_READ, 2, "Cell samples q via edge->node");

    loop_chain_init_loop(chain2, 2, "node_smoothing", LC_SET_NODES, 1);
    loop_chain_set_access(chain2, 2, 0, &q, LC_ACCESS_READ, 1, "Node smooth uses neighbor q");

    run_example_chain("Example 2: Mixed cell/node chain (expected halo depth 3)", chain2);

    loop_chain_destroy(chain1);
    loop_chain_destroy(chain2);
    return 0;
}
