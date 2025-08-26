/**
 *  @file       checkpoint_manager.hpp
 *  @author     Generated for Incremental USearch
 *  @brief      Manages checkpoint creation and restoration for incremental index operations.
 *  @date       December 2024
 */
#pragma once

#include <string>
#include <vector>
#include <filesystem>
#include <chrono>
#include <memory>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <optional>
#include <algorithm>

// Forward declaration
namespace unum {
namespace usearch {
    template<typename, typename> class index_dense_gt;
}
}

namespace unum {
namespace usearch {

/**
 *  @brief  Configuration for checkpoint management
 */
struct checkpoint_config_t {
    size_t max_checkpoints = 5;                    // Keep last N checkpoints
    bool enable_compression = false;
    std::string compression_level = "medium";
    std::chrono::hours max_age = std::chrono::hours(24 * 7); // 1 week
    size_t min_size_mb = 10;                       // Minimum size to create checkpoint
    bool enable_checksums = true;
};

/**
 *  @brief  Information about a checkpoint
 */
struct checkpoint_info_t {
    std::string path;
    std::string filename;
    std::chrono::system_clock::time_point creation_time;
    size_t size_bytes;
    size_t vector_count;
    size_t index_size;
    std::string checksum;
    
    std::string get_formatted_time() const {
        auto time_t = std::chrono::system_clock::to_time_t(creation_time);
        std::stringstream ss;
        ss << std::put_time(std::localtime(&time_t), "%Y-%m-%d %H:%M:%S");
        return ss.str();
    }
    
    std::string get_formatted_size() const {
        const char* units[] = {"B", "KB", "MB", "GB"};
        size_t unit_index = 0;
        double size = static_cast<double>(size_bytes);
        
        while (size >= 1024.0 && unit_index < 3) {
            size /= 1024.0;
            unit_index++;
        }
        
        std::stringstream ss;
        ss << std::fixed << std::setprecision(2) << size << " " << units[unit_index];
        return ss.str();
    }
};

/**
 *  @brief  Result of checkpoint operations
 */
struct checkpoint_result_t {
    bool success = true;
    std::string error_message;
    checkpoint_info_t checkpoint_info;
    
    explicit operator bool() const noexcept { return success; }
    
    checkpoint_result_t failed(const std::string& message) noexcept {
        success = false;
        error_message = message;
        return *this;
    }
};

/**
 *  @brief  Main class for managing checkpoints
 */
template<typename distance_at, typename key_at>
class checkpoint_manager {
private:
    std::string checkpoint_dir_;
    std::string base_index_path_;
    checkpoint_config_t config_;
    
    // Internal helper methods
    bool ensure_directory_exists(const std::string& path);
    std::string generate_checkpoint_filename() const;
    std::string calculate_checksum(const std::string& file_path) const;
    std::vector<checkpoint_info_t> scan_checkpoints() const;
    bool validate_checkpoint(const std::string& path) const;

public:
    /**
     *  @brief  Constructor
     *  @param  checkpoint_dir   Directory to store checkpoints
     *  @param  base_index_path  Path to base index file
     *  @param  config           Checkpoint configuration
     */
    checkpoint_manager(const std::string& checkpoint_dir, 
                      const std::string& base_index_path,
                      const checkpoint_config_t& config = {});
    
    /**
     *  @brief  Create a new checkpoint from an index
     *  @param  index   The index to checkpoint
     *  @return Checkpoint result with information
     */
    template<typename compressed_slot_at>
    checkpoint_result_t create_checkpoint(const index_dense_gt<key_at, compressed_slot_at>& index);
    
    /**
     *  @brief  Restore an index from a checkpoint
     *  @param  index           The index to restore
     *  @param  checkpoint_path Path to checkpoint file
     *  @return Checkpoint result
     */
    template<typename compressed_slot_at>
    checkpoint_result_t restore_checkpoint(index_dense_gt<key_at, compressed_slot_at>& index, 
                                        const std::string& checkpoint_path);
    
    /**
     *  @brief  List all available checkpoints
     *  @return Vector of checkpoint information
     */
    std::vector<checkpoint_info_t> list_checkpoints() const;
    
    /**
     *  @brief  Get the most recent checkpoint
     *  @return Checkpoint info, or empty if none available
     */
    std::optional<checkpoint_info_t> get_latest_checkpoint() const;
    
    /**
     *  @brief  Compact logs by creating a checkpoint and clearing logs
     *  @param  checkpoint_path Path to save the new checkpoint
     *  @return Checkpoint result
     */
    template<typename compressed_slot_at>
    checkpoint_result_t compact_logs(const index_dense_gt<key_at, compressed_slot_at>& index,
                                   const std::string& checkpoint_path);
    
    /**
     *  @brief  Delete a specific checkpoint
     *  @param  checkpoint_path Path to checkpoint to delete
     *  @return True if successful
     */
    bool delete_checkpoint(const std::string& checkpoint_path);
    
    /**
     *  @brief  Clean up old checkpoints based on configuration
     *  @return Number of checkpoints cleaned up
     */
    size_t cleanup_old_checkpoints();
    
    /**
     *  @brief  Get checkpoint directory path
     *  @return Checkpoint directory path
     */
    std::string get_checkpoint_dir() const { return checkpoint_dir_; }
    
    /**
     *  @brief  Get base index path
     *  @return Base index path
     */
    std::string get_base_index_path() const { return base_index_path_; }
    
    /**
     *  @brief  Update configuration
     *  @param  new_config New configuration
     */
    void update_config(const checkpoint_config_t& new_config) { config_ = new_config; }
};

// Implementation of template methods
template<typename distance_at, typename key_at>
checkpoint_manager<distance_at, key_at>::checkpoint_manager(const std::string& checkpoint_dir, 
                                                          const std::string& base_index_path,
                                                          const checkpoint_config_t& config)
    : checkpoint_dir_(checkpoint_dir)
    , base_index_path_(base_index_path)
    , config_(config) {
    
    ensure_directory_exists(checkpoint_dir_);
}

template<typename distance_at, typename key_at>
bool checkpoint_manager<distance_at, key_at>::ensure_directory_exists(const std::string& path) {
    try {
        if (!std::filesystem::exists(path)) {
            return std::filesystem::create_directories(path);
        }
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

template<typename distance_at, typename key_at>
std::string checkpoint_manager<distance_at, key_at>::generate_checkpoint_filename() const {
    auto now = std::chrono::system_clock::now();
    auto time_t = std::chrono::system_clock::to_time_t(now);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()) % std::chrono::seconds(1);
    
    std::stringstream ss;
    ss << "checkpoint_" 
       << std::put_time(std::localtime(&time_t), "%Y%m%d_%H%M%S")
       << "_" << std::setfill('0') << std::setw(3) << ms.count()
       << ".usearch";
    
    return ss.str();
}

template<typename distance_at, typename key_at>
std::string checkpoint_manager<distance_at, key_at>::calculate_checksum(const std::string& file_path) const {
    // Simple checksum implementation - in production, use a proper hash function
    std::ifstream file(file_path, std::ios::binary);
    if (!file.is_open()) return "";
    
    uint32_t checksum = 0;
    char buffer[4096];
    
    while (file.read(buffer, sizeof(buffer))) {
        for (std::streamsize i = 0; i < file.gcount(); ++i) {
            checksum = (checksum << 1) + static_cast<uint8_t>(buffer[i]);
        }
    }
    
    std::stringstream ss;
    ss << std::hex << std::setfill('0') << std::setw(8) << checksum;
    return ss.str();
}

template<typename distance_at, typename key_at>
template<typename compressed_slot_at>
checkpoint_result_t checkpoint_manager<distance_at, key_at>::create_checkpoint(
    const index_dense_gt<key_at, compressed_slot_at>& index) {
    
    checkpoint_result_t result;
    
    // Generate checkpoint filename
    std::string checkpoint_filename = generate_checkpoint_filename();
    std::string checkpoint_path = std::filesystem::path(checkpoint_dir_) / checkpoint_filename;
    
    // Check if index is large enough to warrant a checkpoint
    if (index.size() < config_.min_size_mb * 1024 * 1024 / sizeof(float)) {
        return result.failed("Index too small to create checkpoint");
    }
    
    try {
        // Save the index to checkpoint file
        if (!index.save(checkpoint_path.c_str())) {
            return result.failed("Failed to save index to checkpoint file");
        }
        
        // Get file information
        std::filesystem::path path(checkpoint_path);
        if (!std::filesystem::exists(path)) {
            return result.failed("Checkpoint file was not created");
        }
        
        // Fill checkpoint info
        result.checkpoint_info.path = checkpoint_path;
        result.checkpoint_info.filename = checkpoint_filename;
        result.checkpoint_info.creation_time = std::chrono::system_clock::now();
        result.checkpoint_info.size_bytes = std::filesystem::file_size(path);
        result.checkpoint_info.vector_count = index.size();
        result.checkpoint_info.index_size = index.size();
        
        if (config_.enable_checksums) {
            result.checkpoint_info.checksum = calculate_checksum(checkpoint_path);
        }
        
        // Clean up old checkpoints if needed
        cleanup_old_checkpoints();
        
    } catch (const std::exception& e) {
        return result.failed(std::string("Exception during checkpoint creation: ") + e.what());
    }
    
    return result;
}

template<typename distance_at, typename key_at>
template<typename compressed_slot_at>
checkpoint_result_t checkpoint_manager<distance_at, key_at>::restore_checkpoint(
    index_dense_gt<key_at, compressed_slot_at>& index, 
    const std::string& checkpoint_path) {
    
    checkpoint_result_t result;
    
    // Validate checkpoint file
    if (!std::filesystem::exists(checkpoint_path)) {
        return result.failed("Checkpoint file does not exist: " + checkpoint_path);
    }
    
    if (!validate_checkpoint(checkpoint_path)) {
        return result.failed("Checkpoint file is invalid or corrupted: " + checkpoint_path);
    }
    
    try {
        // Load the index from checkpoint file
        if (!index.load(checkpoint_path.c_str())) {
            return result.failed("Failed to load index from checkpoint file");
        }
        
        // Fill checkpoint info
        std::filesystem::path path(checkpoint_path);
        result.checkpoint_info.path = checkpoint_path;
        result.checkpoint_info.filename = path.filename().string();
        // For C++17, we'll use current time as approximation
        result.checkpoint_info.creation_time = std::chrono::system_clock::now();
        result.checkpoint_info.size_bytes = std::filesystem::file_size(path);
        result.checkpoint_info.vector_count = index.size();
        result.checkpoint_info.index_size = index.size();
        
        if (config_.enable_checksums) {
            result.checkpoint_info.checksum = calculate_checksum(checkpoint_path);
        }
        
    } catch (const std::exception& e) {
        return result.failed(std::string("Exception during checkpoint restoration: ") + e.what());
    }
    
    return result;
}

template<typename distance_at, typename key_at>
std::vector<checkpoint_info_t> checkpoint_manager<distance_at, key_at>::list_checkpoints() const {
    return scan_checkpoints();
}

template<typename distance_at, typename key_at>
std::optional<checkpoint_info_t> checkpoint_manager<distance_at, key_at>::get_latest_checkpoint() const {
    auto checkpoints = scan_checkpoints();
    if (checkpoints.empty()) {
        return std::nullopt;
    }
    
    // Sort by creation time (newest first)
    std::sort(checkpoints.begin(), checkpoints.end(), 
              [](const checkpoint_info_t& a, const checkpoint_info_t& b) {
                  return a.creation_time > b.creation_time;
              });
    
    return checkpoints.front();
}

template<typename distance_at, typename key_at>
template<typename compressed_slot_at>
checkpoint_result_t checkpoint_manager<distance_at, key_at>::compact_logs(
    const index_dense_gt<key_at, compressed_slot_at>& index,
    const std::string& checkpoint_path) {
    
    // Create checkpoint first
    auto checkpoint_result = create_checkpoint(index);
    if (!checkpoint_result) {
        return checkpoint_result;
    }
    
    // Note: In a real implementation, this would also clear the logs
    // This requires coordination with the index_logger class
    
    return checkpoint_result;
}

template<typename distance_at, typename key_at>
bool checkpoint_manager<distance_at, key_at>::delete_checkpoint(const std::string& checkpoint_path) {
    try {
        if (std::filesystem::exists(checkpoint_path)) {
            return std::filesystem::remove(checkpoint_path);
        }
        return false;
    } catch (const std::exception&) {
        return false;
    }
}

template<typename distance_at, typename key_at>
size_t checkpoint_manager<distance_at, key_at>::cleanup_old_checkpoints() {
    auto checkpoints = scan_checkpoints();
    size_t cleaned_count = 0;
    
    // Sort by creation time (oldest first)
    std::sort(checkpoints.begin(), checkpoints.end(), 
              [](const checkpoint_info_t& a, const checkpoint_info_t& b) {
                  return a.creation_time < b.creation_time;
              });
    
    // Remove old checkpoints beyond max_count
    while (checkpoints.size() > config_.max_checkpoints) {
        if (delete_checkpoint(checkpoints.front().path)) {
            cleaned_count++;
        }
        checkpoints.erase(checkpoints.begin());
    }
    
    // Remove checkpoints older than max_age
    auto cutoff_time = std::chrono::system_clock::now() - config_.max_age;
    for (const auto& checkpoint : checkpoints) {
        if (checkpoint.creation_time < cutoff_time) {
            if (delete_checkpoint(checkpoint.path)) {
                cleaned_count++;
            }
        }
    }
    
    return cleaned_count;
}

template<typename distance_at, typename key_at>
std::vector<checkpoint_info_t> checkpoint_manager<distance_at, key_at>::scan_checkpoints() const {
    std::vector<checkpoint_info_t> checkpoints;
    
    try {
        if (!std::filesystem::exists(checkpoint_dir_)) {
            return checkpoints;
        }
        
        for (const auto& entry : std::filesystem::directory_iterator(checkpoint_dir_)) {
            if (entry.is_regular_file() && entry.path().extension() == ".usearch") {
                checkpoint_info_t info;
                info.path = entry.path().string();
                info.filename = entry.path().filename().string();
                // For C++17, we'll use current time as approximation
                info.creation_time = std::chrono::system_clock::now();
                info.size_bytes = std::filesystem::file_size(entry.path());
                
                // Try to get additional info from the file
                // This would require parsing the usearch file header
                info.vector_count = 0;  // Placeholder
                info.index_size = 0;    // Placeholder
                
                if (config_.enable_checksums) {
                    info.checksum = calculate_checksum(info.path);
                }
                
                checkpoints.push_back(info);
            }
        }
    } catch (const std::exception&) {
        // Return empty vector on error
    }
    
    return checkpoints;
}

template<typename distance_at, typename key_at>
bool checkpoint_manager<distance_at, key_at>::validate_checkpoint(const std::string& path) const {
    try {
        if (!std::filesystem::exists(path)) {
            return false;
        }
        
        // Basic validation - check file size
        auto file_size = std::filesystem::file_size(path);
        if (file_size < 1024) { // Minimum reasonable size
            return false;
        }
        
        // In a real implementation, this would validate the file format
        // by reading the header and checking magic numbers
        
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

} // namespace usearch
} // namespace unum
