# Binary Vector Dataset Format Documentation

## Overview

This directory contains vector datasets converted from HDF5 format to a simple binary format optimized for fast loading and processing. The datasets are commonly used benchmarks for approximate nearest neighbor search algorithms.

## File Format Specification

### File Naming Convention

Files follow the pattern: `{dataset}_{type}.{dtype}`

- **dataset**: Base dataset name (e.g., `sift-128-euclidean`, `mnist-784-euclidean`)
- **type**: Data type within the dataset (`train`, `test`, `neighbors`, `distances`)
- **dtype**: Data type suffix indicating the storage format

### Binary Structure

Each file has a simple structure:
```
[Header: 8 bytes] [Data: N bytes]
```

#### Header (8 bytes)
- **Bytes 0-3**: Number of vectors (uint32, little-endian)
- **Bytes 4-7**: Dimension per vector (uint32, little-endian)

#### Data Section
- Raw vector data immediately follows the header
- Data is stored in row-major order (C-style)
- Each vector's components are contiguous in memory
- Total data size = `num_vectors × dimension × sizeof(dtype)`

### Data Type Suffixes

| Suffix | Data Type | Size (bytes) | Description |
|--------|-----------|--------------|-------------|
| `.f32` | float32   | 4            | 32-bit floating point |
| `.f64` | float64   | 8            | 64-bit floating point |
| `.f16` | float16   | 2            | 16-bit floating point |
| `.i32` | int32     | 4            | 32-bit signed integer |
| `.i64` | int64     | 8            | 64-bit signed integer |
| `.u32` | uint32    | 4            | 32-bit unsigned integer |

## Datasets

### SIFT-128 Dataset
Small-scale image feature vectors extracted using SIFT (Scale-Invariant Feature Transform).

| File | Vectors | Dimension | Type | Description |
|------|---------|-----------|------|-------------|
| `sift-128-euclidean_train.f32` | 1,000,000 | 128 | float32 | Training/database vectors |
| `sift-128-euclidean_test.f32` | 10,000 | 128 | float32 | Query vectors for testing |
| `sift-128-euclidean_neighbors.i32` | 10,000 | 100 | int32 | Ground truth: indices of 100 nearest neighbors for each query |
| `sift-128-euclidean_distances.f32` | 10,000 | 100 | float32 | Ground truth: distances to 100 nearest neighbors |

### GIST-960 Dataset
High-dimensional image descriptors from the GIST algorithm, commonly used for scene recognition.

| File | Vectors | Dimension | Type | Description |
|------|---------|-----------|------|-------------|
| `gist-960-euclidean_train.f32` | 1,000,000 | 960 | float32 | Training/database vectors |
| `gist-960-euclidean_test.f32` | 1,000 | 960 | float32 | Query vectors for testing |
| `gist-960-euclidean_neighbors.i32` | 1,000 | 100 | int32 | Ground truth: indices of 100 nearest neighbors for each query |
| `gist-960-euclidean_distances.f32` | 1,000 | 100 | float32 | Ground truth: distances to 100 nearest neighbors |

### MNIST-784 Dataset
Flattened handwritten digit images from the MNIST database.

| File | Vectors | Dimension | Type | Description |
|------|---------|-----------|------|-------------|
| `mnist-784-euclidean_train.f32` | 60,000 | 784 | float32 | Training/database vectors (28×28 pixel images) |
| `mnist-784-euclidean_test.f32` | 10,000 | 784 | float32 | Query vectors for testing |
| `mnist-784-euclidean_neighbors.i32` | 10,000 | 100 | int32 | Ground truth: indices of 100 nearest neighbors for each query |
| `mnist-784-euclidean_distances.f32` | 10,000 | 100 | float32 | Ground truth: distances to 100 nearest neighbors |

## Reading the Files

### C/C++ Example
```c
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

typedef struct {
    uint32_t num_vectors;
    uint32_t dimension;
    float* data;
} VectorDataset;

VectorDataset* load_f32_dataset(const char* filename) {
    FILE* file = fopen(filename, "rb");
    if (!file) return NULL;
    
    VectorDataset* dataset = malloc(sizeof(VectorDataset));
    
    // Read header
    fread(&dataset->num_vectors, sizeof(uint32_t), 1, file);
    fread(&dataset->dimension, sizeof(uint32_t), 1, file);
    
    // Allocate and read data
    size_t data_size = dataset->num_vectors * dataset->dimension;
    dataset->data = malloc(data_size * sizeof(float));
    fread(dataset->data, sizeof(float), data_size, file);
    
    fclose(file);
    return dataset;
}
```

### Python Example
```python
import struct
import numpy as np

def load_binary_vectors(filename):
    with open(filename, 'rb') as f:
        # Read header
        header = f.read(8)
        num_vectors, dimension = struct.unpack('<II', header)
        
        # Determine dtype from file extension
        ext = filename.split('.')[-1]
        dtype_map = {
            'f32': np.float32,
            'f64': np.float64,
            'i32': np.int32,
            'i64': np.int64,
        }
        dtype = dtype_map.get(ext, np.float32)
        
        # Read data
        data = np.fromfile(f, dtype=dtype)
        data = data.reshape(num_vectors, dimension)
        
    return data, num_vectors, dimension
```

## Usage Notes

1. **Memory Requirements**: The largest file is `gist-960-euclidean_train.f32` at 3.6GB. Ensure sufficient RAM when loading.

2. **Endianness**: All multi-byte values are stored in little-endian format.

3. **Ground Truth**: The `neighbors` files contain 0-based indices into the corresponding `train` dataset. The `distances` files contain Euclidean distances.

4. **Evaluation**: To evaluate search accuracy, compare your algorithm's results against the ground truth neighbors and distances.

## File Sizes

| Dataset | Train Size | Test Size | Total Size |
|---------|------------|-----------|------------|
| SIFT-128 | 489 MB | 4.9 MB | ~501 MB |
| GIST-960 | 3.6 GB | 3.7 MB | ~3.6 GB |
| MNIST-784 | 180 MB | 30 MB | ~218 MB |

## Original Source

These datasets were originally in HDF5 format and are standard benchmarks in the approximate nearest neighbor search community. The binary format provides faster loading times and simpler parsing compared to HDF5.