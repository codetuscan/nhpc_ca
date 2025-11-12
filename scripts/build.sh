#!/usr/bin/env bash
# Build script for MPI_OP2 CA Demo

set -euo pipefail

echo "======================================="
echo "  Building MPI_OP2 CA Demo"
echo "======================================="

# Source environment setup
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"

if [ -f "$SCRIPT_DIR/setup_env.sh" ]; then
    echo "Sourcing environment setup..."
    source "$SCRIPT_DIR/setup_env.sh"
fi

# Create build directory
BUILD_DIR="$PROJECT_ROOT/build"
mkdir -p "$BUILD_DIR"

cd "$BUILD_DIR"

# Run CMake
echo ""
echo "Running CMake..."
cmake ..

# Build
echo ""
echo "Building..."
make -j$(nproc)

echo ""
echo "======================================="
echo "  Build complete!"
echo "======================================="
echo ""
echo "Executable: $BUILD_DIR/mesh_loader_demo"
echo ""
echo "To run the demo:"
echo "  cd $PROJECT_ROOT"
echo "  ./build/mesh_loader_demo data/m6wing.h5"
echo ""
