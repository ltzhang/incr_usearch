# USearch Incremental Index Save/Load Implementation Plan

## Current Architecture Analysis

### Memory Management
Based on analysis of the USearch codebase, the current architecture has:

1. **Core Index Structure (`index_gt`)**:
   - Uses memory-mapped files or in-memory storage
   - Hierarchical Navigable Small World (HNSW) graph structure
   - Node-based storage with connectivity information
   - Thread-safe operations for concurrent `add()` calls

2. **Serialization Format**:
   - `index_serialized_header_t` contains metadata (size, connectivity, max_level, entry_slot)
   - Followed by node levels array
   - Then node data (neighbors and connectivity info)
   - Dense vectors stored separately in `index_dense.hpp`

3. **Current Save/Load Process**:
   - **Save**: Entire index written atomically to disk
   - **Load**: Entire index loaded into memory
   - No incremental capabilities - full index rewrite on every save

### Limitations of Current Approach
- **Write Amplification**: Every change requires full index rewrite
- **Latency**: Large indexes take significant time to save
- **Memory Usage**: Requires holding full index in memory during save
- **Crash Safety**: Risk of corruption during save operations

## Proposed Incremental Save/Load Design

### 1. Log-Structured Architecture

#### Vector Log (`.vectors`)
- **Purpose**: Store vectors that have been added/modified
- **Format**: Binary log with entries:
  ```cpp
  struct vector_log_entry_t {
      uint64_t timestamp;     // For ordering
      uint64_t key;          // Vector key
      uint32_t dimension;    // Vector dimension
      uint32_t op_type;      // ADD=1, DELETE=2, UPDATE=3
      float data[];          // Variable-length vector data
  };
  ```
- **Properties**:
  - Write-ahead log (WAL) semantics
  - Synchronous writes for durability
  - Append-only structure

#### Index Modification Log (`.index_ops`)
- **Purpose**: Record structural changes to HNSW graph
- **Format**: Binary log with batched operations:
  ```cpp
  struct index_op_batch_t {
      uint64_t timestamp;
      uint32_t op_count;
      index_operation_t operations[];
  };
  
  struct index_operation_t {
      uint64_t node_key;     // Which node was modified
      uint32_t op_type;      // CONNECT=1, DISCONNECT=2, LEVEL_CHANGE=3
      uint32_t level;        // Target level
      uint64_t neighbor_key; // Connected/disconnected neighbor
      float distance;        // Edge weight
  };
  ```
- **Properties**:
  - Batched writes for efficiency
  - Periodic flush (configurable interval)
  - Crash recovery support

### 2. Modified Index Classes

#### Enhanced `index_dense_gt`
Add incremental persistence capabilities:
```cpp
class index_dense_incremental_gt : public index_dense_gt<...> {
private:
    std::string base_path_;
    std::unique_ptr<vector_log_writer_t> vector_log_;
    std::unique_ptr<index_log_writer_t> index_log_;
    std::mutex log_mutex_;
    
    // Configuration
    size_t checkpoint_threshold_ = 100000;  // Ops before checkpoint
    std::chrono::milliseconds flush_interval_{5000}; // 5s flush
    
public:
    // Enhanced add with logging
    add_result_t add(key_t key, vector_view_t vector) override;
    
    // Incremental save operations
    bool save_incremental();
    bool load_with_replay(const char* base_path);
    bool create_checkpoint();
    
    // Log management
    void flush_logs();
    void compact_logs();
};
```

### 3. Recovery Process

#### Startup Sequence
1. **Load Base Index**: Load last checkpoint file
2. **Replay Vector Log**: 
   - Read all vector operations since checkpoint
   - Apply adds/updates/deletes to vector storage
   - Build set of modified keys
3. **Replay Index Log**:
   - Read all index operations since checkpoint  
   - Apply graph modifications
   - For vectors without index ops, trigger re-insertion
4. **Consistency Check**: Verify index integrity

#### Recovery Algorithm
```cpp
bool load_with_replay(const char* base_path) {
    // 1. Load base checkpoint
    if (!load_checkpoint(base_path))
        return false;
    
    // 2. Replay vector operations
    auto vector_ops = read_vector_log(base_path);
    std::set<key_t> modified_keys;
    
    for (auto& op : vector_ops) {
        switch (op.op_type) {
            case ADD:
            case UPDATE:
                set_vector(op.key, op.data);
                modified_keys.insert(op.key);
                break;
            case DELETE:
                remove_vector(op.key);
                modified_keys.insert(op.key);
                break;
        }
    }
    
    // 3. Replay index operations
    auto index_ops = read_index_log(base_path);
    std::set<key_t> indexed_keys;
    
    for (auto& batch : index_ops) {
        for (auto& op : batch.operations) {
            apply_index_operation(op);
            indexed_keys.insert(op.node_key);
        }
    }
    
    // 4. Re-insert vectors missing from index log
    for (key_t key : modified_keys) {
        if (indexed_keys.find(key) == indexed_keys.end()) {
            // Vector was added but graph operations weren't logged
            reinsert_into_index(key);
        }
    }
    
    return true;
}
```

### 4. Write Path Modifications

#### Add Operation
```cpp
add_result_t add(key_t key, vector_view_t vector) {
    // 1. Synchronously write to vector log
    {
        std::lock_guard lock(log_mutex_);
        if (!vector_log_->write_add(key, vector))
            return add_result_t::failed("Vector log write failed");
    }
    
    // 2. Add to in-memory index
    add_result_t result = base_class::add(key, vector);
    if (!result)
        return result;
    
    // 3. Asynchronously log index operations
    log_index_operations(key, result.operations);
    
    // 4. Check if checkpoint needed
    if (++ops_since_checkpoint_ >= checkpoint_threshold_) {
        schedule_checkpoint();
    }
    
    return result;
}
```

### 5. Performance Optimizations

#### Batching Strategy
- **Vector Log**: Immediate sync for durability
- **Index Log**: Batch writes every N operations or T seconds
- **Background Thread**: Handle periodic flushes and checkpoints

#### Memory Management
- **Log Buffers**: Ring buffers for efficient log writing
- **Compaction**: Merge old logs during checkpoint creation
- **Cache**: Keep recently accessed log entries in memory

### 6. Configuration Options

```cpp
struct incremental_config_t {
    size_t checkpoint_threshold = 100000;        // Operations before checkpoint
    std::chrono::milliseconds flush_interval{5000}; // Index log flush frequency
    size_t vector_log_buffer_size = 64 * 1024;   // Vector log buffer
    size_t index_log_buffer_size = 256 * 1024;   // Index log buffer
    bool enable_compression = true;               // Compress log files
    bool enable_checksums = true;                // Verify log integrity
};
```

### 7. File Layout

```
index_base/
├── checkpoint_000001.usearch     # Base index checkpoint
├── vectors_000001.log            # Vector operations log
├── index_ops_000001.log          # Index operations log  
├── metadata.json                 # Configuration and state
└── locks/
    ├── vector.lock               # Vector log lock
    └── index.lock                # Index log lock
```

### 8. Implementation Phases

#### Phase 1: Basic Logging Infrastructure
- [ ] Implement vector log writer/reader
- [ ] Implement index operation log writer/reader
- [ ] Basic recovery mechanism
- [ ] Unit tests for log operations

#### Phase 2: Index Integration
- [ ] Modify `add()` to write logs
- [ ] Implement replay logic
- [ ] Add checkpoint creation
- [ ] Integration tests

#### Phase 3: Performance & Reliability
- [ ] Batching optimization
- [ ] Background thread for periodic operations
- [ ] Compression and checksums
- [ ] Stress testing and benchmarks

#### Phase 4: Advanced Features
- [ ] Log compaction
- [ ] Configurable thresholds
- [ ] Monitoring and metrics
- [ ] Production hardening

### 9. Testing Strategy

#### Unit Tests
- Log file format correctness
- Individual operation replay
- Edge cases (corruption, partial writes)

#### Integration Tests  
- Full save/load cycles
- Recovery after simulated crashes
- Performance vs. traditional save/load

#### Stress Tests
- High-frequency updates
- Large index sizes
- Concurrent operations
- Long-running stability

### 10. Migration Path

#### Backward Compatibility
- Detect old format indexes automatically
- Provide conversion utility
- Support both modes during transition

#### Migration Tool
```bash
# Convert existing index to incremental format
./usearch_migrate --input old_index.usearch --output incremental_index/

# Verify conversion
./usearch_verify --path incremental_index/
```

This design provides:
- **Durability**: WAL ensures no data loss
- **Performance**: Batched index operations reduce I/O
- **Scalability**: Incremental saves scale with changes, not index size
- **Recovery**: Automatic crash recovery with consistency guarantees
- **Flexibility**: Configurable trade-offs between performance and durability