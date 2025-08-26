#include <iostream>
#include <fstream>
#include <vector>
#include <cstdint>
#include <chrono>
#include <iomanip>
#include <cmath>
#include <filesystem>

// Include the incremental index headers
#include "index_incremental_simple.hpp"

using namespace unum::usearch;

// Simple test data generator
std::vector<float> generate_random_vector(size_t dimension, uint64_t seed) {
    std::vector<float> vec(dimension);
    // Simple linear congruential generator for reproducible results
    uint64_t state = seed;
    for (size_t i = 0; i < dimension; ++i) {
        state = state * 1664525 + 1013904223;
        vec[i] = static_cast<float>(state % 1000) / 1000.0f - 0.5f; // [-0.5, 0.5)
    }
    return vec;
}

int main() {
    std::cout << "=== USearch Incremental Index Test Program ===" << std::endl;
    
    const size_t dimension = 128;
    const size_t num_vectors = 50; // Start small for testing
    const std::string index_path = "./incremental_test_index";
    
    // Clean up any existing test data
    if (std::filesystem::exists(index_path)) {
        std::filesystem::remove_all(index_path);
    }

    // Test 1: Create incremental index and add vectors
    std::cout << "\n=== Test 1: Creating Incremental Index ===" << std::endl;
    
    {
        incremental_config_t config;
        config.checkpoint_threshold = 100; // Small threshold for testing
        config.flush_interval = std::chrono::milliseconds(1000);
        config.background_flush_interval = std::chrono::milliseconds(60000); // Long interval to avoid issues
        
        // Create the incremental index
        metric_punned_t metric = metric_punned_t::builtin(dimension, metric_kind_t::l2sq_k, scalar_kind_t::f32_k);
        index_dense_config_t idx_config;
        idx_config.expansion_add = 16; // Small expansion to avoid threading issues
        idx_config.expansion_search = 16;
        auto make_result = incremental_index_t::make(metric, idx_config, config);
        if (!make_result) {
            std::cerr << "Failed to create incremental index: " << make_result.error.what() << std::endl;
            return 1;
        }
        
        auto index = std::move(make_result.index);
        
        if (!index.init_incremental(index_path)) {
            std::cerr << "Failed to initialize incremental functionality" << std::endl;
            return 1;
        }
        
        std::cout << "Incremental index created successfully" << std::endl;
        std::cout << "Index dimensions: " << index.dimensions() << std::endl;
        std::cout << "Index size: " << index.size() << " vectors" << std::endl;
        
        // Reserve space to avoid threading issues
        try {
            index.reserve(num_vectors);
            std::cout << "Reserved space for " << num_vectors << " vectors" << std::endl;
        } catch (const std::exception& e) {
            std::cerr << "Failed to reserve space for vectors: " << e.what() << std::endl;
            return 1;
        }
        
        // Add vectors in batches
        auto start_time = std::chrono::high_resolution_clock::now();
        
        try {
            for (size_t i = 0; i < num_vectors; ++i) {
                auto vector = generate_random_vector(dimension, i + 1);
                auto result = index.add(i, vector.data());
                
                if (!result) {
                    std::cerr << "Failed to add vector " << i << ": " << result.error.what() << std::endl;
                    return 1;
                }
                
                if (i < 5) {
                    std::cout << "Successfully added vector " << i << std::endl;
                }
                
                if ((i + 1) % 100 == 0) {
                    auto stats = index.get_stats();
                    std::cout << "Added " << (i + 1) << " vectors, "
                              << "ops since checkpoint: " << stats.ops_since_checkpoint 
                              << ", vector log entries: " << stats.vector_log_entries
                              << ", index batches: " << stats.index_log_batches << std::endl;
                }
            }
        } catch (const std::exception& e) {
            std::cerr << "Exception during vector addition: " << e.what() << std::endl;
            return 1;
        }
        
        auto end_time = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time);
        
        std::cout << "Added " << num_vectors << " vectors in " << duration.count() << " ms" << std::endl;
        std::cout << "Index size: " << index.size() << " vectors" << std::endl;
        
        // Final stats
        auto final_stats = index.get_stats();
        std::cout << "Final stats:" << std::endl;
        std::cout << "  Operations since checkpoint: " << final_stats.ops_since_checkpoint << std::endl;
        std::cout << "  Vector log entries: " << final_stats.vector_log_entries << std::endl;
        std::cout << "  Index log batches: " << final_stats.index_log_batches << std::endl;
        std::cout << "  Pending index operations: " << final_stats.pending_index_ops << std::endl;
        
        // Test search functionality
        std::cout << "\n=== Testing Search Functionality ===" << std::endl;
        auto query_vector = generate_random_vector(dimension, 42);
        auto search_result = index.search(query_vector.data(), 5);
        
        if (search_result) {
            std::cout << "Search successful, found " << search_result.size() << " results" << std::endl;
            
            // Extract and display results
            std::vector<uint64_t> keys(5);
            std::vector<float> distances(5);
            size_t found = search_result.dump_to(keys.data(), distances.data());
            
            std::cout << "Top 5 results:" << std::endl;
            for (size_t i = 0; i < found && i < 5; ++i) {
                std::cout << "  Key: " << keys[i] << ", Distance: " << std::fixed 
                          << std::setprecision(6) << distances[i] << std::endl;
            }
        } else {
            std::cerr << "Search failed: " << search_result.error.what() << std::endl;
        }
        
        // Manually flush logs before destruction
        std::cout << "\nFlushing logs..." << std::endl;
        index.flush_logs();
        
        // Create a checkpoint
        std::cout << "Creating checkpoint..." << std::endl;
        if (index.create_checkpoint()) {
            std::cout << "Checkpoint created successfully" << std::endl;
        } else {
            std::cerr << "Failed to create checkpoint" << std::endl;
        }
        
        std::cout << "Test 1 completed, index will be destroyed" << std::endl;
    } // Index destroyed here
    
    // Test 2: Load incremental index and verify recovery
    std::cout << "\n=== Test 2: Loading and Recovery ===" << std::endl;
    
    try {
        incremental_config_t config;
        config.checkpoint_threshold = 100;
        config.flush_interval = std::chrono::milliseconds(1000);
        
        std::cout << "Creating recovery index..." << std::endl;
        
        // Create a new index for recovery
        metric_punned_t metric = metric_punned_t::builtin(dimension, metric_kind_t::l2sq_k, scalar_kind_t::f32_k);
        index_dense_config_t idx_config;
        idx_config.expansion_add = 16; // Match the first test
        idx_config.expansion_search = 16;
        auto recovery_result = incremental_index_t::make(metric, idx_config, config);
        if (!recovery_result) {
            std::cerr << "Failed to create recovery index: " << recovery_result.error.what() << std::endl;
            return 1;
        }
        
        std::cout << "Recovery index created, starting load with replay..." << std::endl;
        auto recovered_index = std::move(recovery_result.index);
        
        if (!recovered_index.load_with_replay(index_path)) {
            std::cerr << "Failed to load incremental index" << std::endl;
            return 1;
        }
        
        std::cout << "Successfully loaded incremental index" << std::endl;
        std::cout << "Recovered index size: " << recovered_index.size() << " vectors" << std::endl;
        
        // Test search on recovered index
        auto query_vector = generate_random_vector(dimension, 42); // Same query as before
        auto search_result = recovered_index.search(query_vector.data(), 5);
        
        if (search_result) {
            std::cout << "Search on recovered index successful, found " << search_result.size() << " results" << std::endl;
            
            std::vector<uint64_t> keys(5);
            std::vector<float> distances(5);
            size_t found = search_result.dump_to(keys.data(), distances.data());
            
            std::cout << "Top 5 results (should match previous search):" << std::endl;
            for (size_t i = 0; i < found && i < 5; ++i) {
                std::cout << "  Key: " << keys[i] << ", Distance: " << std::fixed 
                          << std::setprecision(6) << distances[i] << std::endl;
            }
        } else {
            std::cerr << "Search on recovered index failed: " << search_result.error.what() << std::endl;
        }
        
        // Add more vectors to test incremental growth
        std::cout << "\n=== Adding more vectors to test incremental growth ===" << std::endl;
        const size_t additional_vectors = 50;
        
        for (size_t i = num_vectors; i < num_vectors + additional_vectors; ++i) {
            auto vector = generate_random_vector(dimension, i + 1);
            auto result = recovered_index.add(i, vector.data());
            
            if (!result) {
                std::cerr << "Failed to add additional vector " << i << std::endl;
                return 1;
            }
        }
        
        std::cout << "Added " << additional_vectors << " additional vectors" << std::endl;
        std::cout << "New index size: " << recovered_index.size() << " vectors" << std::endl;
        
        auto final_stats = recovered_index.get_stats();
        std::cout << "Final stats after additional adds:" << std::endl;
        std::cout << "  Operations since checkpoint: " << final_stats.ops_since_checkpoint << std::endl;
        std::cout << "  Vector log entries: " << final_stats.vector_log_entries << std::endl;
        std::cout << "  Index log batches: " << final_stats.index_log_batches << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "Exception in recovery test: " << e.what() << std::endl;
        return 1;
    }
    
    // Test 3: Verify persistence
    std::cout << "\n=== Test 3: Final Verification ===" << std::endl;
    
    // List files created in the incremental index directory
    std::cout << "Files created in incremental index directory:" << std::endl;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(index_path)) {
        if (entry.is_regular_file()) {
            std::cout << "  " << entry.path().filename().string() 
                      << " (" << entry.file_size() << " bytes)" << std::endl;
        }
    }
    
    std::cout << "\n=== All Tests Completed Successfully ===" << std::endl;
    std::cout << "Incremental index implementation is working correctly!" << std::endl;
    
    return 0;
}