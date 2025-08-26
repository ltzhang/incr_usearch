#!/usr/bin/env python3
"""
Convert HDF5 vector datasets to binary format with header.

Binary format:
- 8-byte header: 4 bytes for number of vectors (uint32), 4 bytes for dimension (uint32)
- Followed by raw vector data in the original dtype

Output files are named: {base_name}_{dataset_name}.{dtype_suffix}
"""

import os
import struct
import numpy as np
import h5py
from pathlib import Path


def get_dtype_suffix(dtype):
    """Map numpy dtype to file suffix."""
    dtype_map = {
        np.dtype('float32'): 'f32',
        np.dtype('float64'): 'f64',
        np.dtype('float16'): 'f16',
        np.dtype('int32'): 'i32',
        np.dtype('int64'): 'i64',
        np.dtype('int16'): 'i16',
        np.dtype('int8'): 'i8',
        np.dtype('uint32'): 'u32',
        np.dtype('uint64'): 'u64',
        np.dtype('uint16'): 'u16',
        np.dtype('uint8'): 'u8',
    }
    return dtype_map.get(dtype, 'bin')


def convert_hdf5_to_binary(hdf5_path, output_dir=None):
    """
    Convert all datasets in an HDF5 file to separate binary files.
    
    Args:
        hdf5_path: Path to the input HDF5 file
        output_dir: Directory to save binary files (default: same as HDF5 file)
    """
    hdf5_path = Path(hdf5_path)
    if output_dir is None:
        output_dir = hdf5_path.parent
    else:
        output_dir = Path(output_dir)
        output_dir.mkdir(parents=True, exist_ok=True)
    
    base_name = hdf5_path.stem  # filename without extension
    
    with h5py.File(hdf5_path, 'r') as f:
        print(f"\nProcessing {hdf5_path.name}:")
        
        for dataset_name in f.keys():
            dataset = f[dataset_name]
            data = dataset[:]
            
            # Get dimensions
            if len(data.shape) == 1:
                num_vectors = data.shape[0]
                dimension = 1
            else:
                num_vectors = data.shape[0]
                dimension = np.prod(data.shape[1:])  # Handle multi-dimensional data
                # Flatten if needed
                if len(data.shape) > 2:
                    data = data.reshape(num_vectors, dimension)
            
            # Get appropriate file suffix based on dtype
            suffix = get_dtype_suffix(data.dtype)
            
            # Create output filename
            output_file = output_dir / f"{base_name}_{dataset_name}.{suffix}"
            
            # Write binary file
            with open(output_file, 'wb') as out:
                # Write 8-byte header: num_vectors (4 bytes) + dimension (4 bytes)
                header = struct.pack('<II', num_vectors, dimension)
                out.write(header)
                
                # Write raw data
                data.tofile(out)
            
            # Calculate file size for reporting
            file_size = output_file.stat().st_size
            data_size = data.nbytes
            
            print(f"  {dataset_name}:")
            print(f"    Shape: {dataset.shape}")
            print(f"    Dtype: {data.dtype}")
            print(f"    Output: {output_file.name}")
            print(f"    Vectors: {num_vectors}, Dimension: {dimension}")
            print(f"    File size: {file_size:,} bytes (header: 8, data: {data_size:,})")


def verify_binary_file(binary_path):
    """
    Read and verify a binary file to ensure it was written correctly.
    
    Args:
        binary_path: Path to the binary file to verify
    """
    binary_path = Path(binary_path)
    
    # Determine dtype from file extension
    suffix_to_dtype = {
        'f32': np.float32,
        'f64': np.float64,
        'f16': np.float16,
        'i32': np.int32,
        'i64': np.int64,
        'i16': np.int16,
        'i8': np.int8,
        'u32': np.uint32,
        'u64': np.uint64,
        'u16': np.uint16,
        'u8': np.uint8,
    }
    
    suffix = binary_path.suffix[1:]  # Remove the dot
    dtype = suffix_to_dtype.get(suffix, np.float32)
    
    with open(binary_path, 'rb') as f:
        # Read header
        header = f.read(8)
        num_vectors, dimension = struct.unpack('<II', header)
        
        # Read data
        data = np.fromfile(f, dtype=dtype)
        expected_size = num_vectors * dimension
        
        if data.size == expected_size:
            data = data.reshape(num_vectors, dimension) if dimension > 1 else data
            print(f"\nVerified {binary_path.name}:")
            print(f"  Vectors: {num_vectors}, Dimension: {dimension}")
            print(f"  Data shape: {data.shape}, dtype: {data.dtype}")
            print(f"  Sample (first vector): {data[0][:min(5, dimension)]}...")
            return True
        else:
            print(f"\nError in {binary_path.name}:")
            print(f"  Expected {expected_size} elements, got {data.size}")
            return False


def main():
    """Convert all HDF5 files in the data directory to binary format."""
    data_dir = Path('data')
    
    if not data_dir.exists():
        print(f"Error: {data_dir} directory not found")
        return
    
    # Find all HDF5 files
    hdf5_files = list(data_dir.glob('*.hdf5'))
    
    if not hdf5_files:
        print(f"No HDF5 files found in {data_dir}")
        return
    
    print(f"Found {len(hdf5_files)} HDF5 file(s) to convert")
    
    # Convert each file
    for hdf5_file in hdf5_files:
        convert_hdf5_to_binary(hdf5_file)
    
    print("\n" + "="*60)
    print("Conversion complete. Verifying some files...")
    print("="*60)
    
    # Verify a few converted files as examples
    binary_files = list(data_dir.glob('*.f32')) + list(data_dir.glob('*.i32'))
    for binary_file in binary_files[:6]:  # Verify first 6 files
        verify_binary_file(binary_file)


if __name__ == '__main__':
    main()