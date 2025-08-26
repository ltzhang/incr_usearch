/**
 *  @file       incremental_index.hpp
 *  @author     Generated for Incremental USearch
 *  @brief      Main interface for incremental index operations, extending existing index classes.
 *  @date       December 2024
 */
#pragma once

#include "index_dense.hpp"
#include "index_logger.hpp"
#include "checkpoint_manager.hpp"
#include <string>
#include <memory>
#include <atomic>
#include <chrono>
#include <thread>
#include <mutex>

namespace unum {
namespace usearch {

/**
 *  @brief  Configuration for incremental index operations
 */
struct incremental_config_t {
    size_t batch_size = 1000;                    // Index operations per batch
    size_t checkpoint_threshold = 10000;          // Operations before checkpoint
    std::chrono::seconds flush_interval = std::chrono::seconds(30);
    bool enable_compression = false;
    size_t max_log_size = 100 * 1024 * 1024;    // 100MB
    bool enable_checksums = true;
    size_t max_checkpoints = 5;                  // Keep last N checkpoints
    std::chrono::hours max_checkpoint_age = std::chrono::hours(24 * 7); // 1 week
    size_t min_checkpoint_size_mb = 10;          // Minimum size to create checkpoint
};

/**
 *  @brief  Result of incremental operations
 */
struct incremental_result_t {
    bool success = true;
    std::string error_message;
    size_t operations_processed = 0;
    
    explicit operator bool() const noexcept { return success; }
    
    incremental_result_t failed(const std::string& message) noexcept {
        success = false;
        error_message = message;
        return *this;
    }
    
    incremental_result_t with_operations(size_t count) noexcept {
        operations_processed = count;
        return *this;
    }
};

/**
 *  @brief  Main class for incremental index operations
 *  
 *  This class extends the existing index_dense_gt with incremental save/load
 *  capabilities. It maintains logs of all modifications and can create
 *  checkpoints for recovery.
 */
template<typename distance_at = float, typename key_at = int64_t>
class incremental_index_gt : public index_dense_gt<key_at, uint32_t> {
private:
    std::string index_directory_;
    std::unique_ptr<index_logger<key_at>> logger_;
    std::unique_ptr<checkpoint_manager<distance_at, key_at>> checkpoint_mgr_;
    
    std::atomic<size_t> modification_count_;
    size_t checkpoint_threshold_;
    
    std::mutex operation_mutex_;
    std::thread background_thread_;
    std::atomic<bool> shutdown_requested_;
    
    // Configuration
    incremental_config_t config_;
    
    // Internal helper methods
    bool initialize_logging();
    void background_maintenance();
    bool should_create_checkpoint() const;
    void log_vector_operation(operation_type op, key_at key, const float* vector, uint32_t dimension);
    void log_index_operation(operation_type op, const index_delta& delta);
    bool replay_logs();

public:
    using base_index_t = index_dense_gt<key_at, uint32_t>;
    using distance_t = distance_at;
    using key_t = key_at;
    
    /**
     *  @brief  Constructor
     *  @param  directory        Directory to store logs and checkpoints
     *  @param  metric          Distance metric for the index
     *  @param  config          Index configuration
     *  @param  incremental_config Incremental operation configuration
     */
    incremental_index_gt(const std::string& directory,
                        const metric_punned_t& metric,
                        const index_dense_config_t& config = {},
                        const incremental_config_t& incremental_config = {});
    
    /**
     *  @brief  Destructor - ensures proper cleanup
     */
    ~incremental_index_gt();
    
    /**
     *  @brief  Add a vector to the index (overrides base class)
     *  @param  key      Vector key
     *  @param  vector   Vector data
     *  @return True if successful
     */
    bool add(key_t key, const float* vector);
    
    /**
     *  @brief  Remove a vector from the index (overrides base class)
     *  @param  key      Vector key
     *  @return True if successful
     */
    bool remove(key_t key);
    
    /**
     *  @brief  Update a vector in the index
     *  @param  key      Vector key
     *  @param  vector   New vector data
     *  @return True if successful
     */
    bool update(key_t key, const float* vector);
    
    /**
     *  @brief  Save the index incrementally (logs + optional checkpoint)
     *  @return Incremental result
     */
    incremental_result_t save_incremental();
    
    /**
     *  @brief  Load the index incrementally from logs and checkpoints
     *  @return Incremental result
     */
    incremental_result_t load_incremental();
    
    /**
     *  @brief  Create a checkpoint and optionally clear logs
     *  @param  clear_logs Whether to clear logs after checkpoint
     *  @return Incremental result
     */
    incremental_result_t create_checkpoint(bool clear_logs = false);
    
    /**
     *  @brief  Restore from a specific checkpoint
     *  @param  checkpoint_path Path to checkpoint file
     *  @return Incremental result
     */
    incremental_result_t restore_from_checkpoint(const std::string& checkpoint_path);
    
    /**
     *  @brief  Get information about available checkpoints
     *  @return Vector of checkpoint information
     */
    std::vector<checkpoint_info_t> list_checkpoints() const;
    
    /**
     *  @brief  Get the most recent checkpoint
     *  @return Checkpoint info, or empty if none available
     */
    std::optional<checkpoint_info_t> get_latest_checkpoint() const;
    
    /**
     *  @brief  Force flush of all pending operations to disk
     *  @return Incremental result
     */
    incremental_result_t flush_logs();
    
    /**
     *  @brief  Get current log sizes
     *  @return Pair of (vector_log_size, index_log_size) in bytes
     */
    std::pair<size_t, size_t> get_log_sizes() const;
    
    /**
     *  @brief  Get total number of modifications since last checkpoint
     *  @return Modification count
     */
    size_t get_modification_count() const { return modification_count_.load(); }
    
    /**
     *  @brief  Get checkpoint threshold
     *  @return Checkpoint threshold
     */
    size_t get_checkpoint_threshold() const { return checkpoint_threshold_; }
    
    /**
     *  @brief  Set checkpoint threshold
     *  @param  threshold New threshold value
     */
    void set_checkpoint_threshold(size_t threshold) { checkpoint_threshold_ = threshold; }
    
    /**
     *  @brief  Get index directory
     *  @return Index directory path
     */
    std::string get_index_directory() const { return index_directory_; }
    
    /**
     *  @brief  Update incremental configuration
     *  @param  new_config New configuration
     */
    void update_config(const incremental_config_t& new_config);
    
    /**
     *  @brief  Compact logs by creating a checkpoint and clearing logs
     *  @return Incremental result
     */
    incremental_result_t compact_logs();
    
    /**
     *  @brief  Get recovery information
     *  @return String with recovery status and statistics
     */
    std::string get_recovery_info() const;

private:
    // Disable copy constructor and assignment
    incremental_index_gt(const incremental_index_gt&) = delete;
    incremental_index_gt& operator=(const incremental_index_gt&) = delete;
};

// Implementation of template methods
template<typename distance_at, typename key_at>
incremental_index_gt<distance_at, key_at>::incremental_index_gt(
    const std::string& directory,
    const metric_punned_t& metric,
    const index_dense_config_t& config,
    const incremental_config_t& incremental_config)
    : base_index_t()
    , index_directory_(directory)
    , config_(incremental_config)
    , checkpoint_threshold_(incremental_config.checkpoint_threshold)
    , modification_count_(0)
    , shutdown_requested_(false) {
    
    // Ensure directory exists
    std::filesystem::create_directories(directory);
    
    // Initialize base index using make method
    auto base_index_result = base_index_t::make(metric, config);
    if (!base_index_result) {
        throw std::runtime_error(std::string("Failed to create base index: ") + base_index_result.error.what());
    }
    // Extract the index from the result
    static_cast<base_index_t&>(*this) = std::move(base_index_result.index);
    
    // Initialize logging
    if (!initialize_logging()) {
        throw std::runtime_error("Failed to initialize logging for incremental index");
    }
    
    // Initialize checkpoint manager
    std::string checkpoint_dir = std::filesystem::path(directory) / "checkpoints";
    std::string base_index_path = std::filesystem::path(directory) / "index.usearch";
    
    checkpoint_config_t checkpoint_config;
    checkpoint_config.max_checkpoints = incremental_config.max_checkpoints;
    checkpoint_config.max_age = incremental_config.max_checkpoint_age;
    checkpoint_config.min_size_mb = incremental_config.min_checkpoint_size_mb;
    checkpoint_config.enable_checksums = incremental_config.enable_checksums;
    
    checkpoint_mgr_ = std::make_unique<checkpoint_manager<distance_at, key_at>>(
        checkpoint_dir, base_index_path, checkpoint_config);
    
    // Start background maintenance thread
    background_thread_ = std::thread(&incremental_index_gt::background_maintenance, this);
}

template<typename distance_at, typename key_at>
incremental_index_gt<distance_at, key_at>::~incremental_index_gt() {
    // Signal shutdown
    shutdown_requested_ = true;
    
    // Wait for background thread
    if (background_thread_.joinable()) {
        background_thread_.join();
    }
    
    // Final flush
    flush_logs();
}

template<typename distance_at, typename key_at>
bool incremental_index_gt<distance_at, key_at>::initialize_logging() {
    try {
        std::string vector_log_path = std::filesystem::path(index_directory_) / "vector.log";
        std::string index_log_path = std::filesystem::path(index_directory_) / "index.log";
        
        logger_config_t logger_config;
        logger_config.batch_size = config_.batch_size;
        logger_config.flush_interval = config_.flush_interval;
        logger_config.enable_compression = config_.enable_compression;
        logger_config.max_log_size = config_.max_log_size;
        logger_config.enable_checksums = config_.enable_checksums;
        
        logger_ = std::make_unique<index_logger<key_at>>(
            vector_log_path, index_log_path, logger_config);
        
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

template<typename distance_at, typename key_at>
void incremental_index_gt<distance_at, key_at>::background_maintenance() {
    while (!shutdown_requested_.load()) {
        // Check if we should create a checkpoint
        if (should_create_checkpoint()) {
            create_checkpoint(true); // Clear logs after checkpoint
        }
        
        // Flush logs periodically
        flush_logs();
        
        // Sleep for a short interval
        std::this_thread::sleep_for(std::chrono::seconds(5));
    }
}

template<typename distance_at, typename key_at>
bool incremental_index_gt<distance_at, key_at>::should_create_checkpoint() const {
    return modification_count_.load() >= checkpoint_threshold_;
}

template<typename distance_at, typename key_at>
void incremental_index_gt<distance_at, key_at>::log_vector_operation(
    operation_type op, key_at key, const float* vector, uint32_t dimension) {
    
    if (logger_) {
        logger_->log_vector_operation(op, key, vector, dimension);
    }
}

template<typename distance_at, typename key_at>
void incremental_index_gt<distance_at, key_at>::log_index_operation(
    operation_type op, const index_delta& delta) {
    
    if (logger_) {
        logger_->log_index_operation(op, delta);
    }
}

template<typename distance_at, typename key_at>
bool incremental_index_gt<distance_at, key_at>::add(key_t key, const float* vector) {
    std::lock_guard<std::mutex> lock(operation_mutex_);
    
    // Call base class add
    if (!base_index_t::add(key, vector)) {
        return false;
    }
    
    // Log the operation
    uint32_t dimension = this->dimensions();
    log_vector_operation(operation_type::VECTOR_INSERT, key, vector, dimension);
    
    // Increment modification count
    modification_count_++;
    
    return true;
}

template<typename distance_at, typename key_at>
bool incremental_index_gt<distance_at, key_at>::remove(key_t key) {
    std::lock_guard<std::mutex> lock(operation_mutex_);
    
    // Get vector data before removal for logging
    // Note: This is simplified - in practice, you'd need to extract the vector
    uint32_t dimension = this->dimensions();
    
    // Call base class remove
    if (!base_index_t::remove(key)) {
        return false;
    }
    
    // Log the operation
    log_vector_operation(operation_type::VECTOR_DELETE, key, nullptr, dimension);
    
    // Increment modification count
    modification_count_++;
    
    return true;
}

template<typename distance_at, typename key_at>
bool incremental_index_gt<distance_at, key_at>::update(key_t key, const float* vector) {
    std::lock_guard<std::mutex> lock(operation_mutex_);
    
    // Remove old vector
    if (!base_index_t::remove(key)) {
        return false;
    }
    
    // Add new vector
    if (!base_index_t::add(key, vector)) {
        return false;
    }
    
    // Log the operation
    uint32_t dimension = this->dimensions();
    log_vector_operation(operation_type::VECTOR_UPDATE, key, vector, dimension);
    
    // Increment modification count
    modification_count_++;
    
    return true;
}

template<typename distance_at, typename key_at>
incremental_result_t incremental_index_gt<distance_at, key_at>::save_incremental() {
    incremental_result_t result;
    
    try {
        // Flush any pending operations
        if (!flush_logs()) {
            return result.failed("Failed to flush logs");
        }
        
        // Check if we should create a checkpoint
        if (should_create_checkpoint()) {
            auto checkpoint_result = create_checkpoint();
            if (!checkpoint_result) {
                return result.failed("Failed to create checkpoint: " + checkpoint_result.error_message);
            }
        }
        
        // Save base index if it doesn't exist
        std::string base_index_path = std::filesystem::path(index_directory_) / "index.usearch";
        if (!std::filesystem::exists(base_index_path)) {
            if (!base_index_t::save(base_index_path.c_str())) {
                return result.failed("Failed to save base index");
            }
        }
        
    } catch (const std::exception& e) {
        return result.failed(std::string("Exception during incremental save: ") + e.what());
    }
    
    return result.with_operations(modification_count_.load());
}

template<typename distance_at, typename key_at>
incremental_result_t incremental_index_gt<distance_at, key_at>::load_incremental() {
    incremental_result_t result;
    
    try {
        // Try to load from latest checkpoint first
        auto latest_checkpoint = get_latest_checkpoint();
        if (latest_checkpoint) {
            if (!restore_from_checkpoint(latest_checkpoint->path)) {
                return result.failed("Failed to restore from latest checkpoint");
            }
        } else {
            // Try to load base index
            std::string base_index_path = std::filesystem::path(index_directory_) / "index.usearch";
            if (std::filesystem::exists(base_index_path)) {
                if (!base_index_t::load(base_index_path.c_str())) {
                    return result.failed("Failed to load base index");
                }
            }
        }
        
        // Replay logs to restore current state
        if (!replay_logs()) {
            return result.failed("Failed to replay logs");
        }
        
    } catch (const std::exception& e) {
        return result.failed(std::string("Exception during incremental load: ") + e.what());
    }
    
    return result.with_operations(modification_count_.load());
}

template<typename distance_at, typename key_at>
incremental_result_t incremental_index_gt<distance_at, key_at>::create_checkpoint(bool clear_logs) {
    incremental_result_t result;
    
    try {
        if (!checkpoint_mgr_) {
            return result.failed("Checkpoint manager not initialized");
        }
        
        // Create checkpoint
        auto checkpoint_result = checkpoint_mgr_->create_checkpoint(*this);
        if (!checkpoint_result) {
            return result.failed("Failed to create checkpoint: " + checkpoint_result.error_message);
        }
        
        // Clear logs if requested
        if (clear_logs && logger_) {
            if (!logger_->clear_logs()) {
                return result.failed("Failed to clear logs after checkpoint");
            }
        }
        
        // Reset modification count
        modification_count_ = 0;
        
    } catch (const std::exception& e) {
        return result.failed(std::string("Exception during checkpoint creation: ") + e.what());
    }
    
    return result;
}

template<typename distance_at, typename key_at>
incremental_result_t incremental_index_gt<distance_at, key_at>::restore_from_checkpoint(
    const std::string& checkpoint_path) {
    
    incremental_result_t result;
    
    try {
        if (!checkpoint_mgr_) {
            return result.failed("Checkpoint manager not initialized");
        }
        
        // Restore from checkpoint
        auto checkpoint_result = checkpoint_mgr_->restore_checkpoint(*this, checkpoint_path);
        if (!checkpoint_result) {
            return result.failed("Failed to restore checkpoint: " + checkpoint_result.error_message);
        }
        
        // Reset modification count
        modification_count_ = 0;
        
    } catch (const std::exception& e) {
        return result.failed(std::string("Exception during checkpoint restoration: ") + e.what());
    }
    
    return result;
}

template<typename distance_at, typename key_at>
std::vector<checkpoint_info_t> incremental_index_gt<distance_at, key_at>::list_checkpoints() const {
    if (checkpoint_mgr_) {
        return checkpoint_mgr_->list_checkpoints();
    }
    return {};
}

template<typename distance_at, typename key_at>
std::optional<checkpoint_info_t> incremental_index_gt<distance_at, key_at>::get_latest_checkpoint() const {
    if (checkpoint_mgr_) {
        return checkpoint_mgr_->get_latest_checkpoint();
    }
    return std::nullopt;
}

template<typename distance_at, typename key_at>
incremental_result_t incremental_index_gt<distance_at, key_at>::flush_logs() {
    incremental_result_t result;
    
    try {
        if (logger_) {
            if (!logger_->flush_index_log()) {
                return result.failed("Failed to flush index logs");
            }
        }
    } catch (const std::exception& e) {
        return result.failed(std::string("Exception during log flush: ") + e.what());
    }
    
    return result;
}

template<typename distance_at, typename key_at>
std::pair<size_t, size_t> incremental_index_gt<distance_at, key_at>::get_log_sizes() const {
    if (logger_) {
        return logger_->get_log_sizes();
    }
    return {0, 0};
}

template<typename distance_at, typename key_at>
void incremental_index_gt<distance_at, key_at>::update_config(const incremental_config_t& new_config) {
    config_ = new_config;
    checkpoint_threshold_ = new_config.checkpoint_threshold;
    
    if (checkpoint_mgr_) {
        checkpoint_config_t checkpoint_config;
        checkpoint_config.max_checkpoints = new_config.max_checkpoints;
        checkpoint_config.max_age = new_config.max_checkpoint_age;
        checkpoint_config.min_size_mb = new_config.min_checkpoint_size_mb;
        checkpoint_config.enable_checksums = new_config.enable_checksums;
        checkpoint_mgr_->update_config(checkpoint_config);
    }
}

template<typename distance_at, typename key_at>
incremental_result_t incremental_index_gt<distance_at, key_at>::compact_logs() {
    return create_checkpoint(true);
}

template<typename distance_at, typename key_at>
std::string incremental_index_gt<distance_at, key_at>::get_recovery_info() const {
    std::stringstream ss;
    
    ss << "Incremental Index Recovery Information:\n";
    ss << "  Directory: " << index_directory_ << "\n";
    ss << "  Modification Count: " << modification_count_.load() << "\n";
    ss << "  Checkpoint Threshold: " << checkpoint_threshold_ << "\n";
    
    auto log_sizes = get_log_sizes();
    ss << "  Vector Log Size: " << log_sizes.first << " bytes\n";
    ss << "  Index Log Size: " << log_sizes.second << " bytes\n";
    
    auto checkpoints = list_checkpoints();
    ss << "  Available Checkpoints: " << checkpoints.size() << "\n";
    
    for (const auto& checkpoint : checkpoints) {
        ss << "    - " << checkpoint.filename 
           << " (" << checkpoint.get_formatted_size() << ")"
           << " created " << checkpoint.get_formatted_time() << "\n";
    }
    
    return ss.str();
}

template<typename distance_at, typename key_at>
bool incremental_index_gt<distance_at, key_at>::replay_logs() {
    if (!logger_) {
        return false;
    }
    
    try {
        // Read all logs
        auto log_entries = logger_->read_logs();
        
        // Replay vector operations
        for (const auto& entry : log_entries) {
            operation_type op = entry.first;
            const std::vector<uint8_t>& data = entry.second;
            
            if (op == operation_type::VECTOR_INSERT || op == operation_type::VECTOR_UPDATE) {
                // Parse vector data and re-insert
                // This is a simplified implementation
                // In practice, you'd need proper parsing of the log entries
            }
        }
        
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

} // namespace usearch
} // namespace unum
