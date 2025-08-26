# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

USearch is a high-performance single-file vector similarity search engine written in C++ with bindings for multiple languages. It implements the HNSW (Hierarchical Navigable Small World) algorithm for approximate nearest neighbor search.

## Core Architecture

### C++ Header-Only Library
The core implementation is in three main headers:
- `include/usearch/index.hpp` - Core HNSW implementation, single-header library (~3K SLOC)
- `include/usearch/index_dense.hpp` - High-level C++ interface for dense vectors
- `include/usearch/index_plugins.hpp` - Additional functionality and metrics

Key design principles:
- Header-only C++11 library, no dependencies required for basic usage
- Thread-safe `add()` operations for concurrent index construction
- Memory-mapped file support for serving large indexes from disk
- No exceptions - uses result types for error handling
- Hardware-agnostic with SIMD optimizations via SimSIMD submodule

### Language Bindings Structure
Each language binding wraps the C++ core:
- **Python** (`python/`): PyBind11-based, built via `setup.py`
- **JavaScript** (`javascript/`): N-API bindings, built via `binding.gyp`
- **Rust** (`rust/`): FFI wrapper, built via `build.rs`
- **C** (`c/`): C99 interface exposing core functionality
- **Java** (`java/`): JNI bindings via Gradle
- **Go** (`golang/`): CGO bindings requiring C library
- **C#** (`csharp/`): P/Invoke bindings requiring C library

## Build Commands

### C++ Core Library and Tests
```bash
# Initialize submodules (required first time)
git submodule update --init --recursive

# Build and run C++ tests
cmake -D USEARCH_BUILD_TEST_CPP=1 -D CMAKE_BUILD_TYPE=Release -B build_release
cmake --build build_release --config Release
build_release/test_cpp

# Build with all features enabled
cmake -D CMAKE_BUILD_TYPE=Release \
      -D USEARCH_USE_OPENMP=1 \
      -D USEARCH_USE_SIMSIMD=1 \
      -D USEARCH_USE_JEMALLOC=1 \
      -D USEARCH_BUILD_TEST_CPP=1 \
      -D USEARCH_BUILD_BENCH_CPP=1 \
      -D USEARCH_BUILD_LIB_C=1 \
      -D USEARCH_BUILD_TEST_C=1 \
      -B build_release
cmake --build build_release --config Release
```

### Python Development
```bash
# Install locally for development
pip install -e . --force-reinstall

# Run tests
pip install pytest pytest-repeat numpy
python -m pytest python/scripts/ -s -x -p no:warnings

# Run specific test file
python -m pytest python/scripts/test_index.py -s -x

# Lint Python code
pip install ruff
ruff check python --select=E9,F63,F7,F82
```

### JavaScript/Node.js Development
```bash
# Install dependencies and build
npm install
npm run build-js

# Run tests
npm test

# Build TypeScript
npm run build-js
```

### Rust Development
```bash
# Run tests (single-threaded for safety)
cargo test -p usearch -- --nocapture --test-threads=1

# Run clippy
cargo clippy --all-targets --all-features
```

### Java Development
```bash
# Build and test
gradle clean build
gradle test
```

### Go Development
```bash
# Build C library first
cmake -B build_release -D USEARCH_BUILD_LIB_C=1 -D USEARCH_USE_OPENMP=1 -D USEARCH_USE_SIMSIMD=1
cmake --build build_release --config Release

# Copy library and header, then test
cp build_release/libusearch_c.so golang/  # or .dylib on macOS
cp c/usearch.h golang/
cd golang && LD_LIBRARY_PATH=. go test -v
```

### C# Development
```bash
# Build C library
cmake -B build_artifacts -D USEARCH_BUILD_LIB_C=1 -D USEARCH_USE_OPENMP=1 -D USEARCH_USE_SIMSIMD=1
cmake --build build_artifacts --config Release

# Linux
mkdir -p csharp/lib/runtimes/linux-x64/native
cp build_artifacts/libusearch_c.so csharp/lib/runtimes/linux-x64/native
cd csharp && dotnet test -c Release

# macOS (ARM)
mkdir -p csharp/lib/runtimes/osx-arm64/native
cp build_artifacts/libusearch_c.dylib csharp/lib/runtimes/osx-arm64/native
cd csharp && dotnet test -c Release
```

## Testing Strategy

### Python Tests
Test files in `python/scripts/`:
- `test_index.py` - Core index operations, CRUD, serialization
- `test_distances.py` - Distance metrics validation
- `test_jit.py` - JIT compilation tests
- `test_sparse.py` - Sparse vector support
- `test_sqlite.py` - SQLite extension tests
- `test_tooling.py` - Utility functions

Run with pytest, uses parameterized tests for different:
- Dimensions: 3, 97, 256
- Metrics: Cosine, L2, Hamming, Tanimoto, etc.
- Scalar types: f32, f64, f16, bf16, i8
- Batch sizes: 1, 11, 77

### C++ Tests
- `cpp/test.cpp` - Comprehensive test suite
- `cpp/bench.cpp` - Performance benchmarks
- `c/test.c` - C interface tests

## Key CMake Options

- **Build targets**:
  - `USEARCH_BUILD_TEST_CPP` - C++ test suite
  - `USEARCH_BUILD_BENCH_CPP` - C++ benchmarks
  - `USEARCH_BUILD_LIB_C` - C library
  - `USEARCH_BUILD_TEST_C` - C tests
  - `USEARCH_BUILD_SQLITE` - SQLite extension

- **Dependencies**:
  - `USEARCH_USE_OPENMP` - OpenMP parallelization
  - `USEARCH_USE_SIMSIMD` - SIMD optimizations
  - `USEARCH_USE_JEMALLOC` - JeMalloc memory allocator
  - `USEARCH_USE_FP16LIB` - Half-precision emulation

## Important Implementation Details

### Thread Safety
- The `add()` method is thread-safe for concurrent insertions
- Search operations can run concurrently
- Index reserves memory for thread-local temporary data during initialization

### Memory Management
- No exceptions - uses result types that must be checked
- Supports memory-mapped files via `index.view()` for large indexes
- Pre-allocation via `reserve()` recommended for performance

### Metric Support
Built-in metrics include L2, Cosine, Inner Product, Jaccard, Hamming, Tanimoto, Sorensen, Pearson, Haversine, and Jensen-Shannon divergence. Custom metrics can be implemented via `metric_punned_t`.

### Python Binding Specifics
- Uses PyBind11 for wrapping
- Supports NumPy arrays directly
- JIT compilation support via Numba
- Batch operations for efficiency

## Version Information
Current version: 2.19.14 (from VERSION file and CMakeLists.txt)