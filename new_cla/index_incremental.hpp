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
 * @brief Incremental index that extends index_dense with logging capabilities
 */
template <typename key_at = default_key_t, typename compressed_slot_at = default_slot_t>
class index_dense_incremental_gt : public index_dense_gt<key_at, compressed_slot_at> {
public:
    using base_t = index_dense_gt<key_at, compressed_slot_at>;
    using typename base_t::key_t;
    using typename base_t::distance_t;
    using typename base_t::add_result_t;
    using typename base_t::search_result_t;
    // Import types from base class and global namespace
    using serialization_result_t = unum::usearch::serialization_result_t;

private:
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
        if (!std::filesystem::exists(base_path_)) {
            std::filesystem::create_directories(base_path_);
        }
        
        std::string vector_log_path = base_path_ + "/vectors.log";
        std::string index_log_path = base_path_ + "/index_ops.log";
        
        vector_log_ = std::make_unique<vector_log_writer_t>(vector_log_path);
        index_log_ = std::make_unique<index_log_writer_t>(
            index_log_path, 
            config_.index_log_buffer_size / sizeof(index_operation_t),
            config_.flush_interval
        );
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
    explicit index_dense_incremental_gt(const incremental_config_t& config = {})
        : base_t(), config_(config) {}

    /**
     * @brief Create an incremental index with the specified metric and configuration
     */
    static auto make(metric_punned_t metric,
                    index_dense_config_t idx_config = {},
                    const incremental_config_t& inc_config = {}) {
        
        struct incremental_state_result_t {
            index_dense_incremental_gt index;
            error_t error;
            explicit operator bool() const noexcept { return !error; }
            incremental_state_result_t failed(error_t message) noexcept {
                error = std::move(message);
                return std::move(*this);
            }
        };
        
        // First create the base index
        auto base_result = base_t::make(metric, idx_config);
        if (!base_result) {
            incremental_state_result_t result;
            result.error = std::move(base_result.error);
            return result;
        }
        
        // Create the incremental wrapper
        incremental_state_result_t result;
        result.index = index_dense_incremental_gt(inc_config);
        
        // Copy the base index content (this is a simplification - ideally we'd use move semantics properly)
        static_cast<base_t&>(result.index) = std::move(base_result.index);
        
        return result;
    }

    /**
     * @brief Initialize incremental index at the specified path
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
    ~index_dense_incremental_gt() {
        stop_background_thread();
        
        // Final flush of logs
        if (index_log_) {
            index_log_->flush();
        }
    }

    /**
     * @brief Enhanced add with logging
     */
    add_result_t add(key_t key, b1x8_t const* vector) {
        return add_impl(key, vector, this->dimensions_);
    }

    add_result_t add(key_t key, i8_t const* vector) {
        return add_impl(key, vector, this->dimensions_);
    }

    add_result_t add(key_t key, f16_t const* vector) {
        return add_impl(key, vector, this->dimensions_);
    }

    add_result_t add(key_t key, f32_t const* vector) {
        return add_impl(key, vector, this->dimensions_);
    }

    add_result_t add(key_t key, f64_t const* vector) {
        return add_impl(key, vector, this->dimensions_);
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

        // 3. Add to in-memory index using parent implementation  
        add_result_t result = base_t::add(key, vector);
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
     * @brief Enhanced search with optional exact flag
     */
    search_result_t search(b1x8_t const* vector, std::size_t wanted, 
                          std::size_t threads = 0, bool exact = false) const {
        return base_t::search(vector, wanted, threads, exact);
    }

    search_result_t search(i8_t const* vector, std::size_t wanted,
                          std::size_t threads = 0, bool exact = false) const {
        return base_t::search(vector, wanted, threads, exact);
    }

    search_result_t search(f16_t const* vector, std::size_t wanted,
                          std::size_t threads = 0, bool exact = false) const {
        return base_t::search(vector, wanted, threads, exact);
    }

    search_result_t search(f32_t const* vector, std::size_t wanted,
                          std::size_t threads = 0, bool exact = false) const {
        return base_t::search(vector, wanted, threads, exact);
    }

    search_result_t search(f64_t const* vector, std::size_t wanted,
                          std::size_t threads = 0, bool exact = false) const {
        return base_t::search(vector, wanted, threads, exact);
    }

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
            serialization_result_t result = base_t::save(checkpoint_path.c_str());
            if (!result) {
                checkpoint_in_progress_.store(false);
                return false;
            }

            // Update metadata to point to new checkpoint
            write_metadata(checkpoint_path);
            
            // Reset operation counter
            ops_since_checkpoint_.store(0);
            
            // Optionally, compact/rotate logs here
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
            metadata_file << "{\n";
            metadata_file << "  \"latest_checkpoint\": \"" << checkpoint_path << "\",\n";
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
                serialization_result_t result = base_t::load(latest_checkpoint.c_str());
                if (!result) {
                    return false;
                }
            }

            // 2. Replay vector operations
            std::string vector_log_path = base_path_ + "/vectors.log";
            if (std::filesystem::exists(vector_log_path)) {
                if (!replay_vector_log(vector_log_path)) {
                    return false;
                }
            }

            // 3. Replay index operations  
            std::string index_log_path = base_path_ + "/index_ops.log";
            if (std::filesystem::exists(index_log_path)) {
                if (!replay_index_log(index_log_path)) {
                    return false;
                }
            }

            // 4. Initialize logging for future operations
            init_logs();
            start_background_thread();
            
            return true;
            
        } catch (const std::exception& e) {
            return false;
        }
    }

private:
    std::string find_latest_checkpoint() {
        std::string metadata_path = base_path_ + "/metadata.json";
        if (!std::filesystem::exists(metadata_path)) {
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
                    return line.substr(start + 1, end - start - 1);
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
                            base_t::add(static_cast<key_t>(entry.key), entry.data.data());
                        }
                        break;
                    case vector_op_type_t::DELETE:
                        // Remove vector (if remove method exists)
                        // base_t::remove(static_cast<key_t>(entry.key));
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
using index_dense_incremental_t = index_dense_incremental_gt<>;
using index_dense_incremental_big_t = index_dense_incremental_gt<default_key_t, uint64_t>;

} // namespace usearch
} // namespace unum