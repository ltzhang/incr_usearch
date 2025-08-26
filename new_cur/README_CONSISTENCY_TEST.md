# USearch Incremental Index Consistency Test

## Overview

This test program demonstrates the consistency and reliability of the incremental index save/load functionality. It creates two instances of the incremental index, performs random operations on the first instance, creates checkpoints, and verifies that the second instance can be restored to match the first instance exactly.

## Test Scenario

The test follows this sequence:

1. **Load MNIST Dataset**: Loads 1000 initial vectors from the MNIST dataset
2. **Create Two Indexes**: Creates two identical incremental index instances
3. **Random Operations on Index1**: Performs random add/remove/update operations
4. **Periodic Checkpoints**: Creates checkpoints at random intervals
5. **Consistency Verification**: Restores Index2 from checkpoints and replays operations
6. **Index Comparison**: Verifies both indexes are identical

## Key Testing Features

### Random Operations
- **Add Operations**: 60% probability - adds new vectors to the index
- **Remove Operations**: 30% probability - removes existing vectors
- **Update Operations**: 10% probability - updates existing vectors with noise

### Checkpoint System
- **Automatic Checkpoints**: Created every 50 operations (configurable)
- **Random Checkpoint Creation**: 20% probability after reaching interval
- **Log Clearing**: Logs are cleared after successful checkpoints

### Log Management
- **Batched Operations**: Index operations are batched (configurable batch size)
- **Forced Flushes**: Logs are flushed at specific intervals to test batching
- **Verification Timing**: Consistency checks happen at various log states

### Consistency Verification
- **Checkpoint Restoration**: Index2 is restored from the latest checkpoint
- **Operation Replay**: All operations since checkpoint are replayed
- **Index Comparison**: Basic properties and sizes are compared

## Configuration

The test can be configured through the `TestConfig` struct:

```cpp
struct TestConfig {
    size_t initial_vectors = 1000;        // Initial vectors to load
    size_t max_operations = 500;          // Maximum operations to perform
    size_t checkpoint_interval = 50;      // Operations between checkpoints
    size_t batch_size = 20;               // Index operations per batch
    size_t flush_interval_ms = 100;       // Log flush interval in milliseconds
    size_t verification_interval = 30;    // Operations between verifications
    float add_probability = 0.6;          // Probability of add operation
    float remove_probability = 0.3;       // Probability of remove operation
    float update_probability = 0.1;       // Probability of update operation
    float checkpoint_probability = 0.2;   // Probability of checkpoint after interval
    std::string test_dir = "consistency_test";
};
```

## Building and Running

### Prerequisites
- C++17 compiler (g++ recommended)
- MNIST dataset file: `../data/mnist-784-euclidean_train.f32`
- All incremental index headers in the current directory

### Build
```bash
make -f Makefile.incremental
```

This will create two executables:
- `test_incremental` - Basic incremental index functionality test
- `test_consistency` - Consistency and reliability test

### Run Consistency Test
```bash
make -f Makefile.incremental test-consistency
```

Or run directly:
```bash
./test_consistency
```

### Clean
```bash
make -f Makefile.incremental clean
```

## Test Output

The test provides detailed output showing:

1. **Initialization**: Dataset loading and index creation
2. **Operation Progress**: Real-time operation counts and types
3. **Checkpoint Creation**: When and where checkpoints are created
4. **Consistency Verification**: Results of each verification attempt
5. **Final Statistics**: Complete summary of operations and verifications

### Sample Output
```
=== USearch Incremental Index Consistency Test ===
Loaded 1000 vectors with dimension 784 from ../data/mnist-784-euclidean_train.f32
Indexes initialized successfully
Loading 1000 initial vectors...
  Loaded 1000 vectors...
Initial vectors loaded. Index1 size: 1000

=== Running Random Operations ===
  Operations: 50 (Add: 30, Remove: 15, Update: 5, Checkpoints: 1)
  Creating checkpoint...
  Checkpoint created successfully
  Available checkpoints: 1
  Verifying consistency (verification #1)...
    Restoring index2 from checkpoint: checkpoint_20241227_143022_123.usearch
    Replaying operations since checkpoint...
    Replayed 50 operations
    ✓ Consistency verification PASSED
  Forced log flush at operation 40
  Operations: 100 (Add: 60, Remove: 30, Update: 10, Checkpoints: 2)
```

## Test Scenarios Covered

### 1. Normal Operation Flow
- Sequential operations with periodic checkpoints
- Log batching and flushing
- Incremental saves

### 2. Checkpoint Recovery
- Restore from various checkpoint states
- Replay operations to restore current state
- Verify index consistency

### 3. Log State Testing
- Verification after batched log flush
- Verification with pending batched operations
- Verification with mixed log states

### 4. Edge Cases
- Random operation sequences
- Varying checkpoint intervals
- Mixed operation types

## Expected Results

### Successful Test
- All consistency verifications should pass
- Index sizes and properties should match
- Checkpoints should be created successfully
- Operation replay should restore exact state

### Failure Indicators
- Consistency verification failures
- Checkpoint creation errors
- Operation replay failures
- Index size mismatches

## Troubleshooting

### Common Issues

1. **Dataset Not Found**
   - Ensure MNIST dataset file exists at `../data/mnist-784-euclidean_train.f32`
   - Check file permissions and format

2. **Compilation Errors**
   - Verify all incremental index headers are present
   - Check C++17 compiler support
   - Ensure all dependencies are available

3. **Runtime Errors**
   - Check disk space for test directories
   - Verify file system permissions
   - Check memory availability for large indexes

### Debug Information

The test provides extensive logging:
- Operation details and timing
- Checkpoint creation status
- Log flush operations
- Verification results
- Final statistics and summaries

## Extending the Test

### Adding New Operation Types
1. Extend the `Operation::Type` enum
2. Add operation logic in `run_random_operations()`
3. Update operation replay in `verify_consistency()`
4. Add statistics tracking

### Custom Verification Logic
1. Modify `compare_indexes()` method
2. Add vector content comparison
3. Implement more sophisticated consistency checks
4. Add performance benchmarking

### Configuration Testing
1. Test different batch sizes
2. Vary checkpoint intervals
3. Test different operation probabilities
4. Experiment with flush intervals

## Conclusion

This consistency test provides comprehensive validation of the incremental index system's reliability and correctness. It ensures that:

- Checkpoints are created and restored correctly
- Operation logs are properly maintained and replayed
- Index consistency is preserved across all operations
- The system handles various failure scenarios gracefully

The test is designed to catch issues with:
- Log corruption or loss
- Checkpoint creation failures
- Operation replay errors
- Index state inconsistencies
- Memory management problems

Regular execution of this test helps ensure the incremental index system maintains data integrity and provides reliable recovery mechanisms.
