/**
 *  @file       index_logger.hpp
 *  @author     Generated for Incremental USearch
 *  @brief      Handles writing/reading of modification logs for incremental index operations.
 *  @date       December 2024
 */
#pragma once

#include <fstream>
#include <vector>
#include <string>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <cstring>

namespace unum {
namespace usearch {

// Forward declarations
template<typename key_at> struct vector_log_entry;
template<typename key_at> struct index_log_entry;

/**
 *  @brief  Types of operations that can be logged
 */
enum class operation_type : uint8_t {
    // Vector operations
    VECTOR_INSERT = 1,
    VECTOR_DELETE = 2,
    VECTOR_UPDATE = 3,
    
    // Index operations
    NODE_ADD = 10,
    NODE_DELETE = 11,
    EDGE_ADD = 12,
    EDGE_DELETE = 13,
    LEVEL_CHANGE = 14,
    CONNECTIVITY_CHANGE = 15
};

/**
 *  @brief  Vector log entry structure
 */
template<typename key_at>
struct vector_log_entry {
    uint8_t operation;      // operation_type
    uint64_t timestamp;     // Unix timestamp in microseconds
    key_at key;             // Vector key
    uint32_t dimension;     // Vector dimension
    uint32_t data_size;     // Size of vector data in bytes
    
    // Note: vector_data follows this structure in the log file
    // This is a variable length field
};

/**
 *  @brief  Index log entry structure
 */
template<typename key_at>
struct index_log_entry {
    uint8_t operation;      // operation_type
    uint64_t timestamp;     // Unix timestamp in microseconds
    uint32_t data_size;     // Size of operation-specific data in bytes
    
    // Note: operation_data follows this structure in the log file
    // This is a variable length field
};

/**
 *  @brief  Index delta information for graph modifications
 */
struct index_delta {
    uint32_t node_id;
    uint32_t level;
    uint32_t connectivity;
    std::vector<uint32_t> neighbors;
    std::vector<float> distances;
    
    // Serialization helpers
    uint32_t serialized_size() const {
        return sizeof(uint32_t) * 3 + // node_id, level, connectivity
               sizeof(uint32_t) * neighbors.size() + // neighbors
               sizeof(float) * distances.size();     // distances
    }
    
    void serialize(uint8_t* buffer) const {
        uint8_t* ptr = buffer;
        
        // Write fixed fields
        std::memcpy(ptr, &node_id, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        std::memcpy(ptr, &level, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        std::memcpy(ptr, &connectivity, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        
        // Write variable fields
        if (!neighbors.empty()) {
            std::memcpy(ptr, neighbors.data(), neighbors.size() * sizeof(uint32_t));
            ptr += neighbors.size() * sizeof(uint32_t);
        }
        if (!distances.empty()) {
            std::memcpy(ptr, distances.data(), distances.size() * sizeof(float));
        }
    }
    
    void deserialize(const uint8_t* buffer, uint32_t data_size) {
        const uint8_t* ptr = buffer;
        const uint8_t* end = buffer + data_size;
        
        // Read fixed fields
        if (ptr + sizeof(uint32_t) * 3 > end) return;
        std::memcpy(&node_id, ptr, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        std::memcpy(&level, ptr, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        std::memcpy(&connectivity, ptr, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        
        // Read variable fields (simplified - in practice would need more metadata)
        size_t remaining = end - ptr;
        if (remaining >= sizeof(uint32_t)) {
            size_t neighbor_count = remaining / sizeof(uint32_t);
            neighbors.resize(neighbor_count);
            std::memcpy(neighbors.data(), ptr, neighbor_count * sizeof(uint32_t));
        }
    }
};

/**
 *  @brief  Configuration for index logging
 */
struct logger_config_t {
    size_t batch_size = 1000;                    // Index operations per batch
    std::chrono::seconds flush_interval = std::chrono::seconds(30);
    bool enable_compression = false;
    size_t max_log_size = 100 * 1024 * 1024;    // 100MB
    bool enable_checksums = true;
};

/**
 *  @brief  Result of logging operations
 */
struct logging_result_t {
    bool success = true;
    std::string error_message;
    
    explicit operator bool() const noexcept { return success; }
    
    logging_result_t failed(const std::string& message) noexcept {
        success = false;
        error_message = message;
        return *this;
    }
};

/**
 *  @brief  Main class for handling index logging operations
 */
template<typename key_at>
class index_logger {
private:
    std::string vector_log_path_;
    std::string index_log_path_;
    std::ofstream vector_log_;
    std::ofstream index_log_;
    
    std::vector<index_log_entry<key_at>> index_log_buffer_;
    std::mutex buffer_mutex_;
    
    logger_config_t config_;
    std::chrono::steady_clock::time_point last_flush_;
    size_t total_operations_;
    
    // Internal helper methods
    bool open_logs();
    void close_logs();
    uint64_t get_timestamp();
    bool write_vector_log_entry(const vector_log_entry<key_at>& entry, const float* vector_data);
    bool write_index_log_entry(const index_log_entry<key_at>& entry, const uint8_t* operation_data);
    logging_result_t flush_index_log_internal();

public:
    /**
     *  @brief  Constructor
     *  @param  vector_log_path  Path to vector log file
     *  @param  index_log_path   Path to index log file
     *  @param  config           Logging configuration
     */
    index_logger(const std::string& vector_log_path, 
                 const std::string& index_log_path,
                 const logger_config_t& config = {});
    
    /**
     *  @brief  Destructor - ensures logs are closed
     */
    ~index_logger();
    
    /**
     *  @brief  Log a vector operation (synchronous write)
     *  @param  op       Operation type
     *  @param  key      Vector key
     *  @param  vector   Vector data (nullptr for DELETE operations)
     *  @param  dimension Vector dimension
     *  @return Logging result
     */
    logging_result_t log_vector_operation(operation_type op, key_at key, 
                                        const float* vector, uint32_t dimension);
    
    /**
     *  @brief  Log an index operation (buffered, batched write)
     *  @param  op      Operation type
     *  @param  delta   Index delta information
     *  @return Logging result
     */
    logging_result_t log_index_operation(operation_type op, const index_delta& delta);
    
    /**
     *  @brief  Force flush of buffered index operations to disk
     *  @return Logging result
     */
    logging_result_t flush_index_log();
    
    /**
     *  @brief  Read all log entries from both log files
     *  @return Vector of log entries
     */
    std::vector<std::pair<operation_type, std::vector<uint8_t>>> read_logs();
    
    /**
     *  @brief  Get current log sizes
     *  @return Pair of (vector_log_size, index_log_size) in bytes
     */
    std::pair<size_t, size_t> get_log_sizes() const;
    
    /**
     *  @brief  Clear all log files
     *  @return Logging result
     */
    logging_result_t clear_logs();
    
    /**
     *  @brief  Get total number of operations logged
     *  @return Total operation count
     */
    size_t get_total_operations() const { return total_operations_; }
    
    /**
     *  @brief  Check if logs need flushing (time-based or size-based)
     *  @return True if logs should be flushed
     */
    bool should_flush() const;
};

// Implementation of template methods
template<typename key_at>
index_logger<key_at>::index_logger(const std::string& vector_log_path, 
                                   const std::string& index_log_path,
                                   const logger_config_t& config)
    : vector_log_path_(vector_log_path)
    , index_log_path_(index_log_path)
    , config_(config)
    , last_flush_(std::chrono::steady_clock::now())
    , total_operations_(0) {
    
    if (!open_logs()) {
        throw std::runtime_error("Failed to open log files");
    }
}

template<typename key_at>
index_logger<key_at>::~index_logger() {
    flush_index_log();
    close_logs();
}

template<typename key_at>
bool index_logger<key_at>::open_logs() {
    // Open vector log in append mode
    vector_log_.open(vector_log_path_, std::ios::binary | std::ios::app);
    if (!vector_log_.is_open()) {
        return false;
    }
    
    // Open index log in append mode
    index_log_.open(index_log_path_, std::ios::binary | std::ios::app);
    if (!index_log_.is_open()) {
        vector_log_.close();
        return false;
    }
    
    return true;
}

template<typename key_at>
void index_logger<key_at>::close_logs() {
    if (vector_log_.is_open()) {
        vector_log_.close();
    }
    if (index_log_.is_open()) {
        index_log_.close();
    }
}

template<typename key_at>
uint64_t index_logger<key_at>::get_timestamp() {
    auto now = std::chrono::steady_clock::now();
    auto duration = now.time_since_epoch();
    return std::chrono::duration_cast<std::chrono::microseconds>(duration).count();
}

template<typename key_at>
logging_result_t index_logger<key_at>::log_vector_operation(operation_type op, key_at key, 
                                                           const float* vector, uint32_t dimension) {
    vector_log_entry<key_at> entry;
    entry.operation = static_cast<uint8_t>(op);
    entry.timestamp = get_timestamp();
    entry.key = key;
    entry.dimension = dimension;
    entry.data_size = (vector && op != operation_type::VECTOR_DELETE) ? 
                      dimension * sizeof(float) : 0;
    
    if (!write_vector_log_entry(entry, vector)) {
        return logging_result_t{}.failed("Failed to write vector log entry");
    }
    
    total_operations_++;
    return logging_result_t{};
}

template<typename key_at>
logging_result_t index_logger<key_at>::log_index_operation(operation_type op, const index_delta& delta) {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    
    index_log_entry<key_at> entry;
    entry.operation = static_cast<uint8_t>(op);
    entry.timestamp = get_timestamp();
    entry.data_size = delta.serialized_size();
    
    // Add to buffer
    index_log_buffer_.push_back(entry);
    
    // Check if we should flush
    if (index_log_buffer_.size() >= config_.batch_size || should_flush()) {
        return flush_index_log_internal();
    }
    
    total_operations_++;
    return logging_result_t{};
}

template<typename key_at>
logging_result_t index_logger<key_at>::flush_index_log() {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    return flush_index_log_internal();
}

template<typename key_at>
logging_result_t index_logger<key_at>::flush_index_log_internal() {
    if (index_log_buffer_.empty()) {
        return logging_result_t{};
    }
    
    for (const auto& entry : index_log_buffer_) {
        if (!write_index_log_entry(entry, nullptr)) {
            return logging_result_t{}.failed("Failed to write index log entry");
        }
    }
    
    index_log_buffer_.clear();
    last_flush_ = std::chrono::steady_clock::now();
    
    return logging_result_t{};
}

template<typename key_at>
bool index_logger<key_at>::write_vector_log_entry(const vector_log_entry<key_at>& entry, const float* vector_data) {
    if (!vector_log_.is_open()) return false;
    
    // Write entry header
    vector_log_.write(reinterpret_cast<const char*>(&entry), sizeof(entry));
    
    // Write vector data if present
    if (vector_data && entry.data_size > 0) {
        vector_log_.write(reinterpret_cast<const char*>(vector_data), entry.data_size);
    }
    
    vector_log_.flush();
    return vector_log_.good();
}

template<typename key_at>
bool index_logger<key_at>::write_index_log_entry(const index_log_entry<key_at>& entry, const uint8_t* operation_data) {
    if (!index_log_.is_open()) return false;
    
    // Write entry header
    index_log_.write(reinterpret_cast<const char*>(&entry), sizeof(entry));
    
    // Write operation data if present
    if (operation_data && entry.data_size > 0) {
        index_log_.write(reinterpret_cast<const char*>(operation_data), entry.data_size);
    }
    
    return index_log_.good();
}

template<typename key_at>
std::vector<std::pair<operation_type, std::vector<uint8_t>>> index_logger<key_at>::read_logs() {
    std::vector<std::pair<operation_type, std::vector<uint8_t>>> results;
    
    // Read vector log
    std::ifstream vector_file(vector_log_path_, std::ios::binary);
    if (vector_file.is_open()) {
        while (vector_file.good()) {
            vector_log_entry<key_at> entry;
            if (vector_file.read(reinterpret_cast<char*>(&entry), sizeof(entry))) {
                std::vector<uint8_t> data;
                if (entry.data_size > 0) {
                    data.resize(entry.data_size);
                    vector_file.read(reinterpret_cast<char*>(data.data()), entry.data_size);
                }
                results.emplace_back(static_cast<operation_type>(entry.operation), std::move(data));
            }
        }
    }
    
    // Read index log
    std::ifstream index_file(index_log_path_, std::ios::binary);
    if (index_file.is_open()) {
        while (index_file.good()) {
            index_log_entry<key_at> entry;
            if (index_file.read(reinterpret_cast<char*>(&entry), sizeof(entry))) {
                std::vector<uint8_t> data;
                if (entry.data_size > 0) {
                    data.resize(entry.data_size);
                    index_file.read(reinterpret_cast<char*>(data.data()), entry.data_size);
                }
                results.emplace_back(static_cast<operation_type>(entry.operation), std::move(data));
            }
        }
    }
    
    return results;
}

template<typename key_at>
std::pair<size_t, size_t> index_logger<key_at>::get_log_sizes() const {
    std::ifstream vector_file(vector_log_path_, std::ios::binary | std::ios::ate);
    std::ifstream index_file(index_log_path_, std::ios::binary | std::ios::ate);
    
    size_t vector_size = vector_file.is_open() ? static_cast<size_t>(vector_file.tellg()) : 0;
    size_t index_size = index_file.is_open() ? static_cast<size_t>(index_file.tellg()) : 0;
    
    return {vector_size, index_size};
}

template<typename key_at>
logging_result_t index_logger<key_at>::clear_logs() {
    close_logs();
    
    // Clear vector log
    vector_log_.open(vector_log_path_, std::ios::binary | std::ios::trunc);
    if (!vector_log_.is_open()) {
        return logging_result_t{}.failed("Failed to clear vector log");
    }
    vector_log_.close();
    
    // Clear index log
    index_log_.open(index_log_path_, std::ios::binary | std::ios::trunc);
    if (!index_log_.is_open()) {
        return logging_result_t{}.failed("Failed to clear index log");
    }
    index_log_.close();
    
    // Reopen logs
    if (!open_logs()) {
        return logging_result_t{}.failed("Failed to reopen logs after clearing");
    }
    
    // Clear buffer
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    index_log_buffer_.clear();
    total_operations_ = 0;
    
    return logging_result_t{};
}

template<typename key_at>
bool index_logger<key_at>::should_flush() const {
    auto now = std::chrono::steady_clock::now();
    auto time_since_flush = std::chrono::duration_cast<std::chrono::seconds>(now - last_flush_);
    
    return time_since_flush >= config_.flush_interval;
}

} // namespace usearch
} // namespace unum
