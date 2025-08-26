#include <iostream>
#include <fstream>
#include <vector>
#include <cstdint>
#include <chrono>
#include <iomanip>
#include <cmath>
#include <filesystem>
#include <string>

// Include our incremental index headers
#include "incremental_index.hpp"

using namespace unum::usearch;

// Simple test program for incremental index functionality
int main() {
    std::cout << "=== Incremental Index Test Program ===" << std::endl;
    
    try {
        // Create test directory
        std::string test_dir = "test_incremental";
        std::filesystem::create_directories(test_dir);
        std::cout << "Created test directory: " << test_dir << std::endl;
        
        // Create metric
        metric_punned_t metric = metric_punned_t::builtin(128, metric_kind_t::l2sq_k, scalar_kind_t::f32_k);
        
        // Create index configuration
        index_dense_config_t config;
        config.expansion_add = 64;
        config.expansion_search = 32;
        config.enable_key_lookups = true;
        
        // Create incremental configuration
        incremental_config_t inc_config;
        inc_config.checkpoint_threshold = 100;  // Create checkpoint every 100 operations
        inc_config.batch_size = 50;             // Batch size for index operations
        inc_config.max_checkpoints = 3;         // Keep last 3 checkpoints
        
        std::cout << "Creating incremental index..." << std::endl;
        
        // Create incremental index
        using incremental_index_t = incremental_index_gt<float, int64_t>;
        incremental_index_t inc_index(test_dir, metric, config, inc_config);
        
        std::cout << "Incremental index created successfully!" << std::endl;
        std::cout << "Index directory: " << inc_index.get_index_directory() << std::endl;
        std::cout << "Checkpoint threshold: " << inc_index.get_checkpoint_threshold() << std::endl;
        
        // Generate some test vectors
        const int num_vectors = 200;
        const int dimension = 128;
        std::vector<std::vector<float>> test_vectors(num_vectors, std::vector<float>(dimension));
        
        // Fill with random data
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_real_distribution<float> dis(-1.0f, 1.0f);
        
        for (int i = 0; i < num_vectors; ++i) {
            for (int j = 0; j < dimension; ++j) {
                test_vectors[i][j] = dis(gen);
            }
        }
        
        std::cout << "\nAdding " << num_vectors << " test vectors..." << std::endl;
        
        // Add vectors to the index
        for (int i = 0; i < num_vectors; ++i) {
            if (!inc_index.add(i, test_vectors[i].data())) {
                std::cerr << "Failed to add vector " << i << std::endl;
                continue;
            }
            
            if ((i + 1) % 50 == 0) {
                std::cout << "Added " << (i + 1) << " vectors..." << std::endl;
                std::cout << "  Current modification count: " << inc_index.get_modification_count() << std::endl;
            }
        }
        
        std::cout << "Final index size: " << inc_index.size() << " vectors" << std::endl;
        std::cout << "Final modification count: " << inc_index.get_modification_count() << std::endl;
        
        // Test incremental save
        std::cout << "\nTesting incremental save..." << std::endl;
        auto save_result = inc_index.save_incremental();
        if (save_result) {
            std::cout << "Incremental save successful!" << std::endl;
            std::cout << "  Operations processed: " << save_result.operations_processed << std::endl;
        } else {
            std::cerr << "Incremental save failed: " << save_result.error_message << std::endl;
        }
        
        // Test checkpoint creation
        std::cout << "\nTesting checkpoint creation..." << std::endl;
        auto checkpoint_result = inc_index.create_checkpoint(true);
        if (checkpoint_result) {
            std::cout << "Checkpoint creation successful!" << std::endl;
        } else {
            std::cerr << "Checkpoint creation failed: " << checkpoint_result.error_message << std::endl;
        }
        
        // List available checkpoints
        auto checkpoints = inc_index.list_checkpoints();
        std::cout << "\nAvailable checkpoints: " << checkpoints.size() << std::endl;
        for (const auto& checkpoint : checkpoints) {
            std::cout << "  - " << checkpoint.filename 
                      << " (" << checkpoint.get_formatted_size() << ")"
                      << " created " << checkpoint.get_formatted_time() << std::endl;
        }
        
        // Test search functionality
        std::cout << "\nTesting search functionality..." << std::endl;
        const float* query_vector = test_vectors[0].data();
        auto search_result = inc_index.search(query_vector, 5);
        
        if (search_result) {
            std::vector<int64_t> found_keys(5);
            std::vector<float> found_distances(5);
            size_t found_count = search_result.dump_to(found_keys.data(), found_distances.data());
            
            std::cout << "Search successful! Found " << found_count << " results:" << std::endl;
            for (size_t i = 0; i < found_count; ++i) {
                std::cout << "  " << i + 1 << ". Key: " << found_keys[i] 
                          << ", Distance: " << std::fixed << std::setprecision(6) << found_distances[i] << std::endl;
            }
        } else {
            std::cerr << "Search failed!" << std::endl;
        }
        
        // Get log sizes
        auto log_sizes = inc_index.get_log_sizes();
        std::cout << "\nLog sizes:" << std::endl;
        std::cout << "  Vector log: " << log_sizes.first << " bytes" << std::endl;
        std::cout << "  Index log: " << log_sizes.second << " bytes" << std::endl;
        
        // Get recovery information
        std::cout << "\nRecovery Information:" << std::endl;
        std::cout << inc_index.get_recovery_info() << std::endl;
        
        // Test log compaction
        std::cout << "\nTesting log compaction..." << std::endl;
        auto compact_result = inc_index.compact_logs();
        if (compact_result) {
            std::cout << "Log compaction successful!" << std::endl;
        } else {
            std::cerr << "Log compaction failed: " << compact_result.error_message << std::endl;
        }
        
        // Check log sizes after compaction
        log_sizes = inc_index.get_log_sizes();
        std::cout << "Log sizes after compaction:" << std::endl;
        std::cout << "  Vector log: " << log_sizes.first << " bytes" << std::endl;
        std::cout << "  Index log: " << log_sizes.second << " bytes" << std::endl;
        
        std::cout << "\n=== Incremental Index Test Complete ===" << std::endl;
        
    } catch (const std::exception& e) {
        std::cerr << "Exception occurred: " << e.what() << std::endl;
        return 1;
    }
    
    return 0;
}
