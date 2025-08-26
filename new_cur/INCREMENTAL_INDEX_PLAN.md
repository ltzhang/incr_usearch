# Incremental Index Save/Load Implementation Plan

## Overview
This document outlines the plan to implement incremental index save/load functionality for the usearch vector search engine. Currently, usearch saves the entire index as a whole, which is inefficient for large indexes that are frequently modified.

## Current Architecture Analysis

### Memory Management
- **Index Structure**: The `index_gt` class manages a hierarchical graph structure with nodes at multiple levels
- **Vector Storage**: Vectors are stored separately from the graph structure in `index_dense_gt`
- **Serialization**: Current save/load operations serialize the entire index graph and metadata at once

### Current Save/Load Process
1. **Save**: Serializes header metadata, node levels, and complete graph structure
2. **Load**: Reads entire file into memory and reconstructs the index
3. **Limitation**: No incremental updates - must save entire index even for small changes

## Proposed Incremental Architecture

### 1. Log-Based Approach
Implement a dual-log system to track changes:

#### Vector Log (`vector.log`)
- **Purpose**: Record vector insertions/deletions synchronously
- **Format**: Binary format with operation type, vector ID, and vector data
- **Operations**: INSERT, DELETE, UPDATE
- **Sync**: Written immediately when vectors are modified

#### Index Log (`index.log`)
- **Purpose**: Record graph structure modifications
- **Format**: Binary format with operation type and graph delta information
- **Operations**: NODE_ADD, NODE_DELETE, EDGE_ADD, EDGE_DELETE, LEVEL_CHANGE
- **Sync**: Batched writes for performance (configurable batch size)

### 2. Checkpoint System
- **Threshold**: When modification count exceeds configurable threshold
- **Action**: Save complete index state and clear logs
- **Benefits**: Recovery from corruption, performance optimization

### 3. File Structure
```
index_directory/
├── index.usearch          # Base index file (checkpoint)
├── vector.log            # Vector modification log
├── index.log            # Graph modification log
├── metadata.json        # Log metadata and state
└── checkpoint/          # Checkpoint history
    ├── checkpoint_001.usearch
    ├── checkpoint_002.usearch
    └── ...
```

## Implementation Details

### 1. New Header Files
Create three new header files in `new_cur/`:

#### `incremental_index.hpp`
- Main interface for incremental index operations
- Extends existing index classes with incremental capabilities
- Manages log files and checkpoint operations

#### `index_logger.hpp`
- Handles writing/reading of modification logs
- Implements batching and flushing strategies
- Provides transaction-like semantics

#### `checkpoint_manager.hpp`
- Manages checkpoint creation and restoration
- Handles log compaction and cleanup
- Implements recovery procedures

### 2. Core Classes

#### `incremental_index_gt`
```cpp
template<typename distance_at, typename key_at, typename compressed_slot_at>
class incremental_index_gt : public index_dense_gt<distance_at, compressed_slot_at> {
private:
    std::string index_directory_;
    std::unique_ptr<index_logger> logger_;
    std::unique_ptr<checkpoint_manager> checkpoint_mgr_;
    std::atomic<size_t> modification_count_;
    size_t checkpoint_threshold_;
    
public:
    // Constructor with directory path
    incremental_index_gt(const std::string& directory, 
                        const index_dense_config_t& config = {});
    
    // Override add/remove operations to log changes
    bool add(key_at key, const float* vector) override;
    bool remove(key_at key) override;
    
    // Incremental save/load operations
    bool save_incremental();
    bool load_incremental();
    
    // Checkpoint operations
    bool create_checkpoint();
    bool restore_from_checkpoint(const std::string& checkpoint_path);
    
    // Log management
    void flush_logs();
    size_t get_log_size() const;
};
```

#### `index_logger`
```cpp
class index_logger {
private:
    std::string vector_log_path_;
    std::string index_log_path_;
    std::ofstream vector_log_;
    std::ofstream index_log_;
    std::vector<log_entry> index_log_buffer_;
    size_t batch_size_;
    
public:
    void log_vector_operation(operation_type op, key_t key, const float* vector);
    void log_index_operation(operation_type op, const index_delta& delta);
    void flush_index_log();
    std::vector<log_entry> read_logs();
};
```

#### `checkpoint_manager`
```cpp
class checkpoint_manager {
private:
    std::string checkpoint_dir_;
    std::string base_index_path_;
    
public:
    bool create_checkpoint(const index_dense_gt& index);
    bool restore_checkpoint(index_dense_gt& index, const std::string& path);
    std::vector<std::string> list_checkpoints();
    bool compact_logs(const std::string& checkpoint_path);
};
```

### 3. Log Entry Formats

#### Vector Log Entry
```cpp
struct vector_log_entry {
    uint8_t operation;      // INSERT=1, DELETE=2, UPDATE=3
    uint64_t timestamp;     // Unix timestamp
    key_t key;              // Vector key
    uint32_t dimension;     // Vector dimension
    float vector_data[];    // Variable length vector data
};
```

#### Index Log Entry
```cpp
struct index_log_entry {
    uint8_t operation;      // NODE_ADD=1, NODE_DELETE=2, EDGE_ADD=3, EDGE_DELETE=4
    uint64_t timestamp;     // Unix timestamp
    uint32_t data_size;     // Size of operation-specific data
    uint8_t operation_data[]; // Variable length operation data
};
```

### 4. Recovery Process

#### Load Sequence
1. **Load Base Index**: Load the most recent checkpoint file
2. **Parse Vector Log**: Replay vector operations to ensure all vectors are present
3. **Parse Index Log**: Replay graph modifications to restore current state
4. **Validation**: Verify index consistency and integrity

#### Error Recovery
- **Corrupted Logs**: Fall back to last checkpoint
- **Missing Vectors**: Re-insert vectors from vector log
- **Partial Operations**: Skip incomplete log entries

### 5. Performance Optimizations

#### Batching Strategy
- **Vector Operations**: Immediate write (critical for consistency)
- **Index Operations**: Batch writes with configurable size (default: 1000 operations)
- **Flush Triggers**: Time-based (every N seconds) or count-based (every N operations)

#### Memory Management
- **Log Buffering**: Keep recent operations in memory
- **Lazy Loading**: Load logs only when needed for recovery
- **Compression**: Compress old log files

## Implementation Phases

### Phase 1: Core Infrastructure
1. Copy usearch headers to `new_cur/`
2. Create basic log file structures
3. Implement `index_logger` class
4. Modify `test_usearch.cpp` to use new headers

### Phase 2: Incremental Operations
1. Implement `incremental_index_gt` class
2. Override add/remove operations to log changes
3. Implement basic save/load functionality
4. Add unit tests

### Phase 3: Checkpoint System
1. Implement `checkpoint_manager` class
2. Add checkpoint creation and restoration
3. Implement log compaction
4. Add recovery procedures

### Phase 4: Optimization and Testing
1. Performance tuning
2. Error handling and recovery
3. Integration testing
4. Documentation and examples

## Configuration Options

### Logging Configuration
```cpp
struct incremental_config_t {
    size_t batch_size = 1000;           // Index operations per batch
    size_t checkpoint_threshold = 10000; // Operations before checkpoint
    std::chrono::seconds flush_interval = std::chrono::seconds(30);
    bool enable_compression = true;
    size_t max_log_size = 100 * 1024 * 1024; // 100MB
};
```

### Checkpoint Configuration
```cpp
struct checkpoint_config_t {
    size_t max_checkpoints = 5;         // Keep last N checkpoints
    bool enable_compression = true;
    std::string compression_level = "medium";
};
```

## Benefits

### Performance
- **Faster Saves**: Only write changes instead of entire index
- **Reduced I/O**: Batch operations reduce disk writes
- **Incremental Updates**: Support for real-time modifications

### Reliability
- **Crash Recovery**: Can recover from incomplete operations
- **Checkpoint Safety**: Regular full saves for data safety
- **Log Replay**: Reconstruct index state from logs

### Scalability
- **Large Indexes**: Handle indexes that don't fit in memory
- **Frequent Updates**: Efficient for dynamic datasets
- **Distributed Systems**: Support for shared storage

## Risks and Mitigation

### Data Corruption
- **Mitigation**: Checksums on log entries, checkpoint validation
- **Recovery**: Fallback to last known good checkpoint

### Performance Overhead
- **Mitigation**: Configurable batching, background operations
- **Monitoring**: Log size and performance metrics

### Storage Growth
- **Mitigation**: Automatic log compaction, checkpoint cleanup
- **Monitoring**: Disk space usage alerts

## Testing Strategy

### Unit Tests
- Log entry serialization/deserialization
- Operation replay correctness
- Checkpoint creation and restoration

### Integration Tests
- End-to-end incremental save/load
- Crash recovery scenarios
- Performance benchmarks

### Stress Tests
- Large number of operations
- Concurrent modifications
- Disk space constraints

## Future Enhancements

### Advanced Features
- **Distributed Logging**: Support for remote log storage
- **Incremental Merging**: Merge multiple incremental updates
- **Selective Loading**: Load only specific time ranges
- **Real-time Streaming**: Support for live data ingestion

### Integration
- **Database Backends**: Integration with existing databases
- **Cloud Storage**: Support for cloud-based log storage
- **Monitoring**: Integration with monitoring systems
