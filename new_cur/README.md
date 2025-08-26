# USearch Test Program

This directory contains a comprehensive test program for the USearch vector search library, demonstrating its functionality with real-world datasets.

## Overview

The `test_usearch.cpp` program demonstrates the following USearch capabilities:

- **Vector Index Creation**: Building an approximate nearest neighbor search index
- **Data Loading**: Reading binary vector datasets in the format specified by `BINARY_FORMAT.md`
- **Vector Addition**: Adding training vectors to the index
- **Search Operations**: Performing both approximate and exact nearest neighbor searches
- **Performance Evaluation**: Measuring search accuracy (recall@k) and speed
- **Index Persistence**: Saving and loading indexes to/from disk
- **Comparison**: Comparing approximate vs exact search performance

## Dataset

The test program uses the **MNIST-784** dataset, which contains:
- **Training data**: 60,000 handwritten digit images (784-dimensional vectors)
- **Test data**: 10,000 query vectors
- **Ground truth**: Pre-computed nearest neighbors and distances for evaluation

## Building the Program

### Prerequisites

- C++17 compatible compiler (GCC 7+, Clang 5+, or MSVC 2017+)
- Make utility
- The USearch header files (located in `../usearch/include/`)

### Build Commands

```bash
# Build the program
make

# Build and run
make run

# Build with debug symbols
make debug

# Build optimized release version
make release

# Clean build artifacts
make clean

# Show available targets
make help
```

## Program Output

The test program provides detailed output including:

1. **Data Loading**: Confirmation of dataset loading with vector counts and dimensions
2. **Index Creation**: Index configuration and capacity information
3. **Vector Addition**: Progress updates during training vector insertion
4. **Search Testing**: Individual query results with recall@k scores and search times
5. **Performance Summary**: Average recall@k and search time statistics
6. **Persistence Testing**: Index save/load functionality verification
7. **Search Comparison**: Approximate vs exact search performance comparison

## Expected Results

- **Recall@10**: Should be > 0.8 for approximate search (indicating good accuracy)
- **Search Speed**: Approximate search should be significantly faster than exact search
- **Index Size**: Should match the training dataset size (60,000 vectors)
- **Persistence**: Index should successfully save and load with preserved functionality

## Customization

You can modify the test program to:

- **Use Different Datasets**: Change file paths to use SIFT-128 or GIST-960 datasets
- **Adjust Search Parameters**: Modify `k` values, expansion factors, or metric types
- **Test Different Configurations**: Experiment with various index configurations
- **Add More Metrics**: Implement additional evaluation metrics beyond recall@k

## File Structure

```
new_cur/
├── test_usearch.cpp    # Main test program
├── Makefile           # Build configuration
├── README.md          # This file
└── mnist_index.usearch # Generated index file (after running)
```

## Troubleshooting

### Common Issues

1. **Compilation Errors**: Ensure C++17 support and correct include paths
2. **File Not Found**: Verify data files exist in `../data/` directory
3. **Memory Issues**: MNIST dataset requires ~180MB RAM; larger datasets need more
4. **Performance**: Results may vary based on hardware and compiler optimizations

### Debug Mode

Use `make debug` for detailed debugging information and stack traces.

## Performance Notes

- **First Run**: May be slower due to index construction
- **Subsequent Runs**: Faster due to index persistence
- **Memory Usage**: Scales with dataset size and index configuration
- **Search Speed**: Depends on index parameters and query complexity

## Extending the Test

The program structure makes it easy to add:

- Additional datasets
- Different distance metrics
- More evaluation metrics
- Performance profiling
- Multi-threading tests
- Index optimization experiments
