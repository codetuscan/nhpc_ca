#!/usr/bin/env bash
# Source this file to expose ParMETIS/METIS/GKlib to the local CMake build.
# Usage: source scripts/setup_env.sh

set -euo pipefail

DEPS_ROOT=${DEPS_ROOT:-"$HOME/NHPC_deps"}

export PARMETIS_ROOT=${PARMETIS_ROOT:-"$DEPS_ROOT/parmetis"}
export METIS_ROOT=${METIS_ROOT:-"$DEPS_ROOT/metis"}
export GKLIB_ROOT=${GKLIB_ROOT:-"$DEPS_ROOT/gklib"}

export PARMETIS_INSTALL_PATH="$PARMETIS_ROOT"
export METIS_INSTALL_PATH="$METIS_ROOT"
export GKLIB_INSTALL_PATH="$GKLIB_ROOT"

export CPATH="$PARMETIS_ROOT/include:$METIS_ROOT/include:${CPATH:-}"
export LIBRARY_PATH="$PARMETIS_ROOT/lib:$METIS_ROOT/lib:$GKLIB_ROOT/lib:${LIBRARY_PATH:-}"
export LD_LIBRARY_PATH="$PARMETIS_ROOT/lib:$METIS_ROOT/lib:$GKLIB_ROOT/lib:${LD_LIBRARY_PATH:-}"

printf "PARMETIS_ROOT=%s\n" "$PARMETIS_ROOT"
printf "METIS_ROOT=%s\n" "$METIS_ROOT"
printf "GKLIB_ROOT=%s\n" "$GKLIB_ROOT"
