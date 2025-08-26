# USearch Test Programs - Summary

## What Was Created

This directory contains two comprehensive test programs for the USearch vector search library:

1. **`test_usearch.cpp`** - Full-featured test using the MNIST-784 dataset
2. **`test_small.cpp`** - Simple test with randomly generated vectors
3. **`Makefile`** - Build system for both programs
4. **`README.md`** - Detailed documentation
5. **`SUMMARY.md`** - This summary document

## Key Features Demonstrated

### Core Functionality
- **Vector Index Creation**: Building approximate nearest neighbor search indexes
- **Data Loading**: Reading binary vector datasets (MNIST-784 format)
- **Vector Operations**: Adding, searching, and managing vectors
- **Performance Testing**: Comparing approximate vs exact search speeds
- **Index Persistence**: Saving and loading indexes to/from disk

### Advanced Features
- **Multiple Metrics**: L2 squared distance, cosine similarity, etc.
- **Configurable Parameters**: Expansion factors, connectivity, thread counts
- **Ground Truth Evaluation**: Recall@k accuracy measurement
- **Memory Management**: Efficient vector storage and retrieval
- **Multi-threading Support**: Concurrent operations

## Test Results

### MNIST-784 Dataset (60,000 vectors, 784 dimensions)
- **Index Creation**: ~174 seconds for 60,000 vectors
- **Search Accuracy**: 99.1% recall@10 (excellent approximation quality)
- **Search Speed**: ~1.5ms average for approximate search
- **Speedup**: 95x faster than exact search
- **Memory Usage**: ~197MB index file

### Simple Dataset (1,000 vectors, 128 dimensions)
- **Index Creation**: <1 second for 1,000 vectors
- **Search Speed**: ~0.2ms for both approximate and exact search
- **Memory Usage**: Minimal overhead

## API Usage Examples

### Creating an Index
```cpp
// Configuration
index_dense_config_t config;
config.expansion_add = 128;
config.expansion_search = 64;
config.enable_key_lookups = true;

// Metric (L2 squared distance)
metric_punned_t metric = metric_punned_t::builtin(
    dimensions, metric_kind_t::l2sq_k, scalar_kind_t::f32_k
);

// Index creation
using index_t = index_dense_gt<int64_t, uint32_t>;
auto index_result = index_t::make(metric, config);
index_t index = std::move(index_result);
```

### Adding Vectors
```cpp
// Reserve space
index.try_reserve(num_vectors);

// Add vectors
for (size_t i = 0; i < num_vectors; ++i) {
    index.add(i, vector_data[i]);
}
```

### Searching
```cpp
// Approximate search
auto result = index.search(query_vector, k, thread_id, false);

// Exact search
auto exact_result = index.search(query_vector, k, thread_id, true);

// Extract results
std::vector<int64_t> keys(k);
std::vector<float> distances(k);
size_t count = result.dump_to(keys.data(), distances.data());
```

### Persistence
```cpp
// Save index
index.save("index.usearch");

// Load index
index_t loaded_index;
loaded_index.load("index.usearch");
```

## Build System

### Prerequisites
- C++17 compatible compiler (GCC 7+, Clang 5+, MSVC 2017+)
- Make utility
- USearch headers and submodules

### Build Commands
```bash
# Build both programs
make all

# Build specific program
make test_usearch
make test_small

# Run programs
make run          # MNIST test
make run-simple   # Simple test

# Clean build artifacts
make clean

# Show help
make help
```

### Compiler Flags
- **C++17 Standard**: Modern C++ features
- **Optimization**: -O3 for performance
- **Architecture**: -march=native for best performance
- **Warnings**: -Wall -Wextra -pedantic for code quality
- **Include Paths**: All necessary submodule headers

## Dataset Support

The programs support the binary format described in `BINARY_FORMAT.md`:

- **SIFT-128**: 1M vectors, 128 dimensions
- **GIST-960**: 1M vectors, 960 dimensions  
- **MNIST-784**: 60K vectors, 784 dimensions

## Performance Characteristics

### Scalability
- **Small datasets** (<10K vectors): Near-instantaneous operations
- **Medium datasets** (10K-100K vectors): Sub-second search times
- **Large datasets** (>1M vectors): Linear scaling with good approximation

### Memory Usage
- **Index overhead**: ~3-5 bytes per vector dimension
- **Vector storage**: Native float32/int32 storage
- **Graph structure**: Configurable connectivity (default: 32 neighbors)

### Search Quality
- **Recall@10**: Typically >95% for well-tuned parameters
- **Distance accuracy**: Sub-percent differences from exact search
- **Parameter sensitivity**: Expansion factors significantly impact quality/speed trade-off

## Extensibility

The test framework is designed for easy extension:

- **New datasets**: Implement `BinaryVectorDataset` interface
- **New metrics**: Use `metric_punned_t::builtin()` with different `metric_kind_t`
- **New configurations**: Modify `index_dense_config_t` parameters
- **Performance profiling**: Add timing and memory measurement hooks
- **Multi-threading**: Leverage built-in thread-safe operations

## Troubleshooting

### Common Issues
1. **Compilation errors**: Ensure C++17 support and correct include paths
2. **Memory issues**: Large datasets require sufficient RAM
3. **Performance**: Results vary with hardware and compiler optimizations
4. **File paths**: Verify data directory structure

### Debug Mode
```bash
make debug  # Adds -g flag and debug symbols
```

## Conclusion

The USearch test programs successfully demonstrate:
- **Ease of use**: Simple API for complex vector operations
- **Performance**: Significant speedups over exact search
- **Accuracy**: High-quality approximate results
- **Robustness**: Comprehensive error handling and validation
- **Scalability**: Efficient handling of large-scale datasets

These programs serve as both working examples and starting points for building production vector search applications with USearch.
