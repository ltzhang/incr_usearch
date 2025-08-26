#pragma once
#include "index_dense.hpp" 
#include "incremental_log.hpp"
#include <thread>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>

namespace unum {
namespace usearch {

/**
 * @brief Configuration for incremental index persistence
 */
struct incremental_config_t {
    size_t checkpoint_threshold = 100000;        // Operations before checkpoint
    std::chrono::milliseconds flush_interval{5000}; // Index log flush frequency
    size_t vector_log_buffer_size = 64 * 1024;   // Vector log buffer
    size_t index_log_buffer_size = 256 * 1024;   // Index log buffer
    bool enable_compression = false;             // Compress log files (not implemented)
    bool enable_checksums = false;               // Verify log integrity (not implemented)
    std::chrono::milliseconds background_flush_interval{10000}; // Background thread flush
};

/**
 * @brief Incremental index wrapper around index_dense_gt
 */
template <typename key_at = default_key_t, typename compressed_slot_at = default_slot_t>
class incremental_index_wrapper_gt {
public:
    using base_index_t = index_dense_gt<key_at, compressed_slot_at>;
    using key_t = key_at;
    using distance_t = typename base_index_t::distance_t;
    using add_result_t = typename base_index_t::add_result_t;
    using search_result_t = typename base_index_t::search_result_t;
    using serialization_result_t = unum::usearch::serialization_result_t;

private:
    base_index_t index_;  // Composition instead of inheritance
    std::string base_path_;
    incremental_config_t config_;
    
    // Logging infrastructure  
    std::unique_ptr<vector_log_writer_t> vector_log_;
    std::unique_ptr<index_log_writer_t> index_log_;
    mutable std::mutex log_mutex_;
    
    // Operational counters
    std::atomic<size_t> ops_since_checkpoint_{0};
    std::atomic<bool> checkpoint_in_progress_{false};
    
    // Background thread for periodic operations
    std::atomic<bool> should_stop_background_{false};
    std::unique_ptr<std::thread> background_thread_;

    void init_logs() {
        try {
            if (!std::filesystem::exists(base_path_)) {
                std::filesystem::create_directories(base_path_);
            }
            
            std::string vector_log_path = base_path_ + "/vectors.log";
            std::string index_log_path = base_path_ + "/index_ops.log";
            
            std::cerr << "Creating vector log writer for: " << vector_log_path << std::endl;
            vector_log_ = std::make_unique<vector_log_writer_t>(vector_log_path);
            std::cerr << "Vector log writer created successfully" << std::endl;
            
            std::cerr << "Creating index log writer for: " << index_log_path << std::endl;
            index_log_ = std::make_unique<index_log_writer_t>(
                index_log_path, 
                config_.index_log_buffer_size / sizeof(index_operation_t),
                config_.flush_interval
            );
            std::cerr << "Index log writer created successfully" << std::endl;
        } catch (const std::exception& e) {
            std::cerr << "Exception in init_logs: " << e.what() << std::endl;
            throw;
        }
    }

    void start_background_thread() {
        background_thread_ = std::make_unique<std::thread>([this]() {
            while (!should_stop_background_.load()) {
                std::this_thread::sleep_for(config_.background_flush_interval);
                
                if (!should_stop_background_.load()) {
                    // Periodic flush of index log
                    if (index_log_) {
                        index_log_->flush();
                    }
                    
                    // Check if checkpoint is needed
                    if (ops_since_checkpoint_.load() >= config_.checkpoint_threshold && 
                        !checkpoint_in_progress_.load()) {
                        create_checkpoint_async();
                    }
                }
            }
        });
    }

    void stop_background_thread() {
        should_stop_background_.store(true);
        if (background_thread_ && background_thread_->joinable()) {
            background_thread_->join();
        }
    }

public:
    explicit incremental_index_wrapper_gt(base_index_t&& base_index, const incremental_config_t& config = {})
        : index_(std::move(base_index)), config_(config) {}

    // Move constructor and assignment
    incremental_index_wrapper_gt(incremental_index_wrapper_gt&& other) noexcept
        : index_(std::move(other.index_)), 
          base_path_(std::move(other.base_path_)),
          config_(other.config_),
          vector_log_(std::move(other.vector_log_)),
          index_log_(std::move(other.index_log_)),
          ops_since_checkpoint_(other.ops_since_checkpoint_.load()),
          checkpoint_in_progress_(other.checkpoint_in_progress_.load()),
          should_stop_background_(other.should_stop_background_.load()),
          background_thread_(std::move(other.background_thread_)) {
        // Stop the other instance's background thread
        other.should_stop_background_.store(true);
    }

    incremental_index_wrapper_gt& operator=(incremental_index_wrapper_gt&& other) noexcept {
        if (this != &other) {
            stop_background_thread();
            
            index_ = std::move(other.index_);
            base_path_ = std::move(other.base_path_);
            config_ = other.config_;
            vector_log_ = std::move(other.vector_log_);
            index_log_ = std::move(other.index_log_);
            ops_since_checkpoint_.store(other.ops_since_checkpoint_.load());
            checkpoint_in_progress_.store(other.checkpoint_in_progress_.load());
            should_stop_background_.store(other.should_stop_background_.load());
            background_thread_ = std::move(other.background_thread_);
            
            // Stop the other instance
            other.should_stop_background_.store(true);
        }
        return *this;
    }

    // Delete copy constructor and assignment
    incremental_index_wrapper_gt(const incremental_index_wrapper_gt&) = delete;
    incremental_index_wrapper_gt& operator=(const incremental_index_wrapper_gt&) = delete;

    /**
     * @brief Factory method to create incremental index
     */
    struct incremental_result_t {
        incremental_index_wrapper_gt index;
        error_t error;
        
        explicit operator bool() const noexcept { return !error; }
        incremental_result_t failed(error_t message) noexcept {
            error = std::move(message);
            return std::move(*this);
        }
    };

    static incremental_result_t make(metric_punned_t metric,
                                   index_dense_config_t idx_config = {},
                                   const incremental_config_t& inc_config = {}) {
        
        // First create the base index
        auto base_result = base_index_t::make(metric, idx_config);
        if (!base_result) {
            incremental_result_t result{incremental_index_wrapper_gt(base_index_t{}, inc_config)};
            result.error = std::move(base_result.error);
            return result;
        }
        
        // Create the incremental wrapper
        incremental_result_t result{incremental_index_wrapper_gt(std::move(base_result.index), inc_config)};
        return result;
    }

    /**
     * @brief Initialize incremental functionality at the specified path
     */
    bool init_incremental(const std::string& base_path) {
        base_path_ = base_path;
        
        try {
            init_logs();
            start_background_thread();
            return true;
        } catch (const std::exception& e) {
            return false;
        }
    }

    /**
     * @brief Destructor ensures clean shutdown
     */
    ~incremental_index_wrapper_gt() {
        stop_background_thread();
        
        // Final flush of logs
        if (index_log_) {
            index_log_->flush();
        }
    }

    // Forward methods to underlying index with logging

    /**
     * @brief Enhanced add with logging
     */
    add_result_t add(key_t key, f32_t const* vector) {
        return add_impl(key, vector, index_.dimensions());
    }

    add_result_t add(key_t key, f64_t const* vector) {
        return add_impl(key, vector, index_.dimensions());
    }

    add_result_t add(key_t key, f16_t const* vector) {
        return add_impl(key, vector, index_.dimensions());
    }

    add_result_t add(key_t key, i8_t const* vector) {
        return add_impl(key, vector, index_.dimensions());
    }

    add_result_t add(key_t key, b1x8_t const* vector) {
        return add_impl(key, vector, index_.dimensions());
    }

private:
    template<typename scalar_t>
    add_result_t add_impl(key_t key, scalar_t const* vector, size_t dimensions) {
        // 1. Convert to float for logging (assuming f32 storage)
        std::vector<float> vector_f32(dimensions);
        for (size_t i = 0; i < dimensions; ++i) {
            vector_f32[i] = static_cast<float>(vector[i]);
        }

        // 2. Synchronously write to vector log for durability
        {
            std::lock_guard<std::mutex> lock(log_mutex_);
            if (vector_log_ && !vector_log_->write_add(
                static_cast<uint64_t>(key), 
                static_cast<uint32_t>(dimensions), 
                vector_f32.data())) {
                add_result_t result;
                result.error = error_t("Vector log write failed");
                return result;
            }
        }

        // 3. Add to in-memory index
        add_result_t result = index_.add(key, vector);
        if (!result) {
            return result;
        }

        // 4. Log index operations asynchronously
        if (index_log_) {
            // Log that this key was added (simplified - real implementation would track graph changes)
            index_log_->log_level_change(static_cast<uint64_t>(key), 0);
        }

        // 5. Update operation counter
        ops_since_checkpoint_.fetch_add(1);

        return result;
    }

public:
    /**
     * @brief Forward search operations
     */
    search_result_t search(f32_t const* vector, std::size_t wanted, 
                          std::size_t threads = 0, bool exact = false) const {
        return index_.search(vector, wanted, threads, exact);
    }

    search_result_t search(f64_t const* vector, std::size_t wanted,
                          std::size_t threads = 0, bool exact = false) const {
        return index_.search(vector, wanted, threads, exact);
    }

    search_result_t search(f16_t const* vector, std::size_t wanted,
                          std::size_t threads = 0, bool exact = false) const {
        return index_.search(vector, wanted, threads, exact);
    }

    search_result_t search(i8_t const* vector, std::size_t wanted,
                          std::size_t threads = 0, bool exact = false) const {
        return index_.search(vector, wanted, threads, exact);
    }

    search_result_t search(b1x8_t const* vector, std::size_t wanted,
                          std::size_t threads = 0, bool exact = false) const {
        return index_.search(vector, wanted, threads, exact);
    }

    // Forward other methods
    std::size_t size() const { return index_.size(); }
    std::size_t capacity() const { return index_.capacity(); }
    std::size_t dimensions() const { return index_.dimensions(); }
    void reserve(std::size_t n) { index_.reserve(n); }

    /**
     * @brief Create a checkpoint (full index save) 
     */
    bool create_checkpoint() {
        if (checkpoint_in_progress_.load()) {
            return false; // Checkpoint already in progress
        }

        checkpoint_in_progress_.store(true);
        
        try {
            // Generate checkpoint filename with timestamp
            auto now = std::chrono::system_clock::now();
            auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(
                now.time_since_epoch()).count();
            
            std::string checkpoint_path = base_path_ + "/checkpoint_" + 
                                        std::to_string(timestamp) + ".usearch";
            
            // Save the current index state
            serialization_result_t result = index_.save(checkpoint_path.c_str());
            if (!result) {
                checkpoint_in_progress_.store(false);
                return false;
            }

            // Update metadata to point to new checkpoint
            write_metadata(checkpoint_path);
            
            // Reset operation counter
            ops_since_checkpoint_.store(0);
            
            checkpoint_in_progress_.store(false);
            return true;
            
        } catch (const std::exception& e) {
            checkpoint_in_progress_.store(false);
            return false;
        }
    }

private:
    void create_checkpoint_async() {
        // In a production system, this would run in a separate thread
        // For simplicity, we'll run it synchronously 
        create_checkpoint();
    }

    void write_metadata(const std::string& checkpoint_path) {
        std::string metadata_path = base_path_ + "/metadata.json";
        std::ofstream metadata_file(metadata_path);
        if (metadata_file.is_open()) {
            // Store just the filename, not the full path
            std::string filename = std::filesystem::path(checkpoint_path).filename().string();
            
            metadata_file << "{\n";
            metadata_file << "  \"latest_checkpoint\": \"" << filename << "\",\n";
            metadata_file << "  \"checkpoint_threshold\": " << config_.checkpoint_threshold << ",\n";
            metadata_file << "  \"version\": \"1.0\"\n";
            metadata_file << "}\n";
            metadata_file.close();
        }
    }

public:
    /**
     * @brief Load index with log replay
     */
    bool load_with_replay(const std::string& base_path) {
        base_path_ = base_path;
        
        try {
            // 1. Load base checkpoint if it exists
            std::string latest_checkpoint = find_latest_checkpoint();
            if (!latest_checkpoint.empty()) {
                std::cerr << "Loading checkpoint from: " << latest_checkpoint << std::endl;
                serialization_result_t result = index_.load(latest_checkpoint.c_str());
                if (!result) {
                    std::cerr << "Failed to load checkpoint: " << result.error.what() << std::endl;
                    return false;
                }
                std::cerr << "Checkpoint loaded successfully" << std::endl;
            } else {
                std::cerr << "No checkpoint found to load" << std::endl;
            }

            // 2. Replay vector operations
            std::string vector_log_path = base_path_ + "/vectors.log";
            if (std::filesystem::exists(vector_log_path)) {
                std::cerr << "Replaying vector log from: " << vector_log_path << std::endl;
                if (!replay_vector_log(vector_log_path)) {
                    std::cerr << "Failed to replay vector log" << std::endl;
                    return false;
                }
                std::cerr << "Vector log replay completed successfully" << std::endl;
            } else {
                std::cerr << "Vector log not found: " << vector_log_path << std::endl;
            }

            // 3. Replay index operations  
            std::string index_log_path = base_path_ + "/index_ops.log";
            if (std::filesystem::exists(index_log_path)) {
                std::cerr << "Replaying index log from: " << index_log_path << std::endl;
                if (!replay_index_log(index_log_path)) {
                    std::cerr << "Failed to replay index log" << std::endl;
                    return false;
                }
                std::cerr << "Index log replay completed successfully" << std::endl;
            } else {
                std::cerr << "Index log not found: " << index_log_path << std::endl;
            }

            // 4. Initialize logging for future operations
            std::cerr << "About to initialize logging..." << std::endl;
            init_logs();
            std::cerr << "Logging initialized, starting background thread..." << std::endl;
            start_background_thread();
            std::cerr << "Background thread started" << std::endl;
            
            return true;
            
        } catch (const std::exception& e) {
            std::cerr << "Exception in load_with_replay: " << e.what() << std::endl;
            return false;
        }
    }

private:
    std::string find_latest_checkpoint() {
        std::string metadata_path = base_path_ + "/metadata.json";
        if (!std::filesystem::exists(metadata_path)) {
            std::cerr << "Metadata file not found: " << metadata_path << std::endl;
            return "";
        }

        // Simple metadata parsing - in production would use JSON library
        std::ifstream metadata_file(metadata_path);
        std::string line;
        while (std::getline(metadata_file, line)) {
            size_t pos = line.find("\"latest_checkpoint\":");
            if (pos != std::string::npos) {
                size_t start = line.find('"', pos + 20);
                size_t end = line.find('"', start + 1);
                if (start != std::string::npos && end != std::string::npos) {
                    std::string checkpoint_path = line.substr(start + 1, end - start - 1);
                    std::cerr << "Found checkpoint path: " << checkpoint_path << std::endl;
                    
                    // If path is relative to base_path, make it absolute
                    if (checkpoint_path.find(base_path_) == std::string::npos) {
                        checkpoint_path = base_path_ + "/" + checkpoint_path;
                    }
                    
                    std::cerr << "Using checkpoint path: " << checkpoint_path << std::endl;
                    return checkpoint_path;
                }
            }
        }
        return "";
    }

    bool replay_vector_log(const std::string& vector_log_path) {
        try {
            vector_log_reader_t reader(vector_log_path);
            auto entries = reader.read_all();
            
            for (const auto& entry : entries) {
                switch (entry.op_type) {
                    case vector_op_type_t::ADD:
                    case vector_op_type_t::UPDATE:
                        // Re-add vectors (this will overwrite existing)
                        if (!entry.data.empty()) {
                            index_.add(static_cast<key_t>(entry.key), entry.data.data());
                        }
                        break;
                    case vector_op_type_t::DELETE:
                        // Remove vector (if remove method exists)
                        // index_.remove(static_cast<key_t>(entry.key));
                        break;
                }
            }
            
            return true;
        } catch (const std::exception& e) {
            return false;
        }
    }

    bool replay_index_log(const std::string& index_log_path) {
        try {
            index_log_reader_t reader(index_log_path);
            auto batches = reader.read_all();
            
            // For now, we just count operations since we don't have direct graph manipulation
            size_t total_ops = 0;
            for (const auto& batch : batches) {
                total_ops += batch.operations.size();
            }
            
            ops_since_checkpoint_.store(total_ops);
            return true;
        } catch (const std::exception& e) {
            return false;
        }
    }

public:
    /**
     * @brief Manual flush of pending logs
     */
    void flush_logs() {
        if (index_log_) {
            index_log_->flush();
        }
    }

    /**
     * @brief Get statistics about the incremental index
     */
    struct incremental_stats_t {
        size_t ops_since_checkpoint;
        size_t pending_index_ops;
        uint64_t vector_log_entries;
        uint64_t index_log_batches;
        bool checkpoint_in_progress;
    };

    incremental_stats_t get_stats() const {
        incremental_stats_t stats;
        stats.ops_since_checkpoint = ops_since_checkpoint_.load();
        stats.checkpoint_in_progress = checkpoint_in_progress_.load();
        stats.pending_index_ops = index_log_ ? index_log_->pending_operations() : 0;
        stats.vector_log_entries = vector_log_ ? vector_log_->entries_written() : 0;
        stats.index_log_batches = index_log_ ? index_log_->batches_written() : 0;
        return stats;
    }
};

// Type aliases for common configurations
using incremental_index_t = incremental_index_wrapper_gt<>;
using incremental_index_big_t = incremental_index_wrapper_gt<default_key_t, uint64_t>;

} // namespace usearch
} // namespace unum