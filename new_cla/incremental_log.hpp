#pragma once
#include <fstream>
#include <vector>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <memory>

namespace unum {
namespace usearch {

/**
 * @brief Vector operation types for the vector log
 */
enum class vector_op_type_t : uint32_t {
    ADD = 1,
    DELETE = 2,  
    UPDATE = 3
};

/**
 * @brief Index graph operation types
 */
enum class index_op_type_t : uint32_t {
    CONNECT = 1,
    DISCONNECT = 2,
    LEVEL_CHANGE = 3
};

/**
 * @brief Entry in the vector operations log
 */
struct vector_log_entry_t {
    uint64_t timestamp;     // Microseconds since epoch
    uint64_t key;          // Vector key
    uint32_t dimension;    // Vector dimension 
    vector_op_type_t op_type; // Operation type
    uint32_t data_size;    // Size of vector data in bytes
    // Variable-length vector data follows
    
    static constexpr size_t header_size() {
        return sizeof(timestamp) + sizeof(key) + sizeof(dimension) + 
               sizeof(op_type) + sizeof(data_size);
    }
};

/**
 * @brief Single index graph operation
 */
struct index_operation_t {
    uint64_t node_key;     // Which node was modified
    index_op_type_t op_type; // Operation type
    uint32_t level;        // Target level
    uint64_t neighbor_key; // Connected/disconnected neighbor  
    float distance;        // Edge weight
    uint32_t padding;      // For alignment
};

/**
 * @brief Batch of index operations
 */
struct index_op_batch_t {
    uint64_t timestamp;    // Microseconds since epoch
    uint32_t op_count;     // Number of operations in batch
    uint32_t batch_size;   // Total size in bytes
    // Variable-length operations follow
    
    static constexpr size_t header_size() {
        return sizeof(timestamp) + sizeof(op_count) + sizeof(batch_size);
    }
};

/**
 * @brief Write-ahead log for vector operations
 */
class vector_log_writer_t {
private:
    std::ofstream file_;
    std::string path_;
    mutable std::mutex mutex_;
    uint64_t entries_written_ = 0;

    uint64_t get_timestamp() const {
        auto now = std::chrono::high_resolution_clock::now();
        return std::chrono::duration_cast<std::chrono::microseconds>(
            now.time_since_epoch()).count();
    }

public:
    explicit vector_log_writer_t(const std::string& path) : path_(path) {
        file_.open(path_, std::ios::binary | std::ios::app);
        if (!file_.is_open()) {
            throw std::runtime_error("Failed to open vector log file: " + path_);
        }
    }

    ~vector_log_writer_t() {
        if (file_.is_open()) {
            file_.flush();
            file_.close();
        }
    }

    bool write_add(uint64_t key, uint32_t dimension, const float* data) {
        return write_operation(key, dimension, vector_op_type_t::ADD, data);
    }

    bool write_update(uint64_t key, uint32_t dimension, const float* data) {
        return write_operation(key, dimension, vector_op_type_t::UPDATE, data);
    }

    bool write_delete(uint64_t key) {
        return write_operation(key, 0, vector_op_type_t::DELETE, nullptr);
    }

private:
    bool write_operation(uint64_t key, uint32_t dimension, 
                        vector_op_type_t op_type, const float* data) {
        std::lock_guard<std::mutex> lock(mutex_);
        
        vector_log_entry_t entry;
        entry.timestamp = get_timestamp();
        entry.key = key;
        entry.dimension = dimension;
        entry.op_type = op_type;
        entry.data_size = dimension * sizeof(float);

        // Write header
        file_.write(reinterpret_cast<const char*>(&entry), vector_log_entry_t::header_size());
        
        // Write vector data if present
        if (data && dimension > 0) {
            file_.write(reinterpret_cast<const char*>(data), entry.data_size);
        }
        
        // Ensure durability
        file_.flush();
        
        if (!file_.good()) {
            return false;
        }
        
        ++entries_written_;
        return true;
    }

public:
    uint64_t entries_written() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return entries_written_;
    }
};

/**
 * @brief Reader for vector operations log
 */
class vector_log_reader_t {
private:
    std::ifstream file_;
    std::string path_;

public:
    struct vector_entry_t {
        uint64_t timestamp;
        uint64_t key;
        uint32_t dimension;
        vector_op_type_t op_type;
        std::vector<float> data;
    };

    explicit vector_log_reader_t(const std::string& path) : path_(path) {
        file_.open(path_, std::ios::binary);
        if (!file_.is_open()) {
            throw std::runtime_error("Failed to open vector log file: " + path_);
        }
    }

    bool read_next(vector_entry_t& entry) {
        vector_log_entry_t header;
        
        // Read header
        file_.read(reinterpret_cast<char*>(&header), vector_log_entry_t::header_size());
        if (!file_.good() || file_.gcount() != vector_log_entry_t::header_size()) {
            return false;
        }
        
        entry.timestamp = header.timestamp;
        entry.key = header.key;
        entry.dimension = header.dimension;
        entry.op_type = header.op_type;
        
        // Read vector data if present
        if (header.data_size > 0) {
            entry.data.resize(header.dimension);
            file_.read(reinterpret_cast<char*>(entry.data.data()), header.data_size);
            if (!file_.good() || static_cast<size_t>(file_.gcount()) != header.data_size) {
                return false;
            }
        } else {
            entry.data.clear();
        }
        
        return true;
    }

    std::vector<vector_entry_t> read_all() {
        std::vector<vector_entry_t> entries;
        vector_entry_t entry;
        
        file_.seekg(0, std::ios::beg);
        while (read_next(entry)) {
            entries.push_back(std::move(entry));
        }
        
        return entries;
    }

    bool exists() const {
        return std::filesystem::exists(path_);
    }
};

/**
 * @brief Batched writer for index operations log
 */
class index_log_writer_t {
private:
    std::ofstream file_;
    std::string path_;
    mutable std::mutex mutex_;
    std::vector<index_operation_t> pending_ops_;
    size_t max_batch_size_;
    uint64_t batches_written_ = 0;
    
    std::chrono::steady_clock::time_point last_flush_;
    std::chrono::milliseconds flush_interval_;

    uint64_t get_timestamp() const {
        auto now = std::chrono::high_resolution_clock::now();
        return std::chrono::duration_cast<std::chrono::microseconds>(
            now.time_since_epoch()).count();
    }

public:
    explicit index_log_writer_t(const std::string& path, 
                               size_t max_batch_size = 1000,
                               std::chrono::milliseconds flush_interval = std::chrono::milliseconds(5000))
        : path_(path), max_batch_size_(max_batch_size), flush_interval_(flush_interval) {
        
        file_.open(path_, std::ios::binary | std::ios::app);
        if (!file_.is_open()) {
            throw std::runtime_error("Failed to open index log file: " + path_);
        }
        
        last_flush_ = std::chrono::steady_clock::now();
        pending_ops_.reserve(max_batch_size_);
    }

    ~index_log_writer_t() {
        flush();
        if (file_.is_open()) {
            file_.close();
        }
    }

    void log_connect(uint64_t node_key, uint32_t level, uint64_t neighbor_key, float distance) {
        log_operation({node_key, index_op_type_t::CONNECT, level, neighbor_key, distance, 0});
    }

    void log_disconnect(uint64_t node_key, uint32_t level, uint64_t neighbor_key) {
        log_operation({node_key, index_op_type_t::DISCONNECT, level, neighbor_key, 0.0f, 0});
    }

    void log_level_change(uint64_t node_key, uint32_t new_level) {
        log_operation({node_key, index_op_type_t::LEVEL_CHANGE, new_level, 0, 0.0f, 0});
    }

private:
    void log_operation(const index_operation_t& op) {
        std::lock_guard<std::mutex> lock(mutex_);
        
        pending_ops_.push_back(op);
        
        // Check if we need to flush
        auto now = std::chrono::steady_clock::now();
        bool should_flush = (pending_ops_.size() >= max_batch_size_) ||
                           (now - last_flush_ >= flush_interval_);
        
        if (should_flush) {
            flush_unlocked();
        }
    }

    void flush_unlocked() {
        if (pending_ops_.empty()) {
            return;
        }

        index_op_batch_t batch_header;
        batch_header.timestamp = get_timestamp();
        batch_header.op_count = static_cast<uint32_t>(pending_ops_.size());
        batch_header.batch_size = static_cast<uint32_t>(
            index_op_batch_t::header_size() + 
            pending_ops_.size() * sizeof(index_operation_t));

        // Write batch header
        file_.write(reinterpret_cast<const char*>(&batch_header), 
                   index_op_batch_t::header_size());
        
        // Write operations
        file_.write(reinterpret_cast<const char*>(pending_ops_.data()),
                   pending_ops_.size() * sizeof(index_operation_t));
        
        file_.flush();
        
        if (file_.good()) {
            ++batches_written_;
        }
        
        pending_ops_.clear();
        last_flush_ = std::chrono::steady_clock::now();
    }

public:
    void flush() {
        std::lock_guard<std::mutex> lock(mutex_);
        flush_unlocked();
    }

    uint64_t batches_written() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return batches_written_;
    }

    size_t pending_operations() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return pending_ops_.size();
    }
};

/**
 * @brief Reader for index operations log
 */
class index_log_reader_t {
private:
    std::ifstream file_;
    std::string path_;

public:
    struct index_batch_t {
        uint64_t timestamp;
        std::vector<index_operation_t> operations;
    };

    explicit index_log_reader_t(const std::string& path) : path_(path) {
        file_.open(path_, std::ios::binary);
        if (!file_.is_open()) {
            throw std::runtime_error("Failed to open index log file: " + path_);
        }
    }

    bool read_next_batch(index_batch_t& batch) {
        index_op_batch_t header;
        
        // Read batch header
        file_.read(reinterpret_cast<char*>(&header), index_op_batch_t::header_size());
        if (!file_.good() || file_.gcount() != index_op_batch_t::header_size()) {
            return false;
        }
        
        batch.timestamp = header.timestamp;
        batch.operations.resize(header.op_count);
        
        // Read operations
        size_t ops_size = header.op_count * sizeof(index_operation_t);
        file_.read(reinterpret_cast<char*>(batch.operations.data()), ops_size);
        if (!file_.good() || static_cast<size_t>(file_.gcount()) != ops_size) {
            return false;
        }
        
        return true;
    }

    std::vector<index_batch_t> read_all() {
        std::vector<index_batch_t> batches;
        index_batch_t batch;
        
        file_.seekg(0, std::ios::beg);
        while (read_next_batch(batch)) {
            batches.push_back(std::move(batch));
        }
        
        return batches;
    }

    bool exists() const {
        return std::filesystem::exists(path_);
    }
};

} // namespace usearch
} // namespace unum