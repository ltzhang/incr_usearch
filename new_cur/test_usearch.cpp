#include <iostream>
#include <fstream>
#include <vector>
#include <cstdint>
#include <chrono>
#include <iomanip>
#include <cmath>
#include <filesystem>

// Include the usearch headers from current directory
#include "index.hpp"
#include "index_dense.hpp"
#include "index_plugins.hpp"
#include "incremental_index.hpp"

using namespace unum::usearch;

// Binary file reading utilities based on BINARY_FORMAT.md
struct BinaryVectorDataset {
    uint32_t num_vectors;
    uint32_t dimension;
    std::vector<float> data;
    
    bool load(const std::string& filename) {
        std::ifstream file(filename, std::ios::binary);
        if (!file.is_open()) {
            std::cerr << "Failed to open file: " << filename << std::endl;
            return false;
        }
        
        // Read header (8 bytes)
        file.read(reinterpret_cast<char*>(&num_vectors), sizeof(uint32_t));
        file.read(reinterpret_cast<char*>(&dimension), sizeof(uint32_t));
        
        // Read data
        size_t data_size = num_vectors * dimension;
        data.resize(data_size);
        file.read(reinterpret_cast<char*>(data.data()), data_size * sizeof(float));
        
        if (!file.good()) {
            std::cerr << "Error reading data from file: " << filename << std::endl;
            return false;
        }
        
        std::cout << "Loaded " << num_vectors << " vectors with dimension " << dimension 
                  << " from " << filename << std::endl;
        return true;
    }
    
    const float* get_vector(size_t index) const {
        if (index >= num_vectors) return nullptr;
        return data.data() + index * dimension;
    }
};

// Function to compute recall@k
double compute_recall_at_k(const std::vector<int32_t>& ground_truth, 
                          const std::vector<int64_t>& search_results, 
                          int k) {
    if (ground_truth.size() < k || search_results.size() < k) {
        return 0.0;
    }
    
    int matches = 0;
    for (int i = 0; i < k; ++i) {
        for (int j = 0; j < k; ++j) {
            if (ground_truth[i] == search_results[j]) {
                matches++;
                break;
            }
        }
    }
    
    return static_cast<double>(matches) / k;
}

int main() {
    std::cout << "=== USearch Vector Search Test Program ===" << std::endl;
    std::cout << "Testing with MNIST-784 dataset" << std::endl << std::endl;
    
    // Load training data
    BinaryVectorDataset train_data;
    if (!train_data.load("../data/mnist-784-euclidean_train.f32")) {
        std::cerr << "Failed to load training data" << std::endl;
        return 1;
    }
    
    // Load test data
    BinaryVectorDataset test_data;
    if (!test_data.load("../data/mnist-784-euclidean_test.f32")) {
        std::cerr << "Failed to load test data" << std::endl;
        return 1;
    }
    
    // Load ground truth neighbors
    BinaryVectorDataset neighbors_data;
    if (!neighbors_data.load("../data/mnist-784-euclidean_neighbors.i32")) {
        std::cerr << "Failed to load neighbors data" << std::endl;
        return 1;
    }
    
    // Load ground truth distances
    BinaryVectorDataset distances_data;
    if (!distances_data.load("../data/mnist-784-euclidean_distances.f32")) {
        std::cerr << "Failed to load distances data" << std::endl;
        return 1;
    }
    
    std::cout << "\n=== Creating USearch Index ===" << std::endl;
    
    // Create index configuration
    index_dense_config_t config;
    config.expansion_add = 128;
    config.expansion_search = 64;
    config.enable_key_lookups = true;
    
    // Create the metric
    metric_punned_t metric = metric_punned_t::builtin(train_data.dimension, metric_kind_t::l2sq_k, scalar_kind_t::f32_k);
    
    // Create the index using the static make method
    using index_t = index_dense_gt<int64_t, uint32_t>;
    auto index_result = index_t::make(metric, config);
    if (!index_result) {
        std::cerr << "Failed to create index: " << index_result.error.what() << std::endl;
        return 1;
    }
    index_t index = std::move(index_result);
    
    // Reserve space for vectors
    if (!index.try_reserve(train_data.num_vectors)) {
        std::cerr << "Failed to reserve space in index" << std::endl;
        return 1;
    }
    
    std::cout << "Index created with " << train_data.dimension << " dimensions" << std::endl;
    std::cout << "Reserved space for " << train_data.num_vectors << " vectors" << std::endl;
    
    // Add training vectors to the index
    std::cout << "\n=== Adding Training Vectors ===" << std::endl;
    auto start_time = std::chrono::high_resolution_clock::now();
    
    for (uint32_t i = 0; i < train_data.num_vectors; ++i) {
        const float* vector = train_data.get_vector(i);
        if (!index.add(i, vector)) {
            std::cerr << "Failed to add vector " << i << std::endl;
            return 1;
        }
        
        if ((i + 1) % 10000 == 0) {
            std::cout << "Added " << (i + 1) << " vectors..." << std::endl;
        }
    }
    
    auto end_time = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time);
    
    std::cout << "Added " << train_data.num_vectors << " vectors in " 
              << duration.count() << " ms" << std::endl;
    std::cout << "Index size: " << index.size() << " vectors" << std::endl;
    
    // Test search functionality
    std::cout << "\n=== Testing Search Functionality ===" << std::endl;
    
    const int num_test_queries = std::min(100, static_cast<int>(test_data.num_vectors));
    const int k = 10; // Search for top 10 nearest neighbors
    
    std::vector<double> recalls;
    std::vector<double> search_times;
    
    for (int query_idx = 0; query_idx < num_test_queries; ++query_idx) {
        const float* query_vector = test_data.get_vector(query_idx);
        
        // Perform search
        auto search_start = std::chrono::high_resolution_clock::now();
        auto search_result = index.search(query_vector, k);
        auto search_end = std::chrono::high_resolution_clock::now();
        
        if (!search_result) {
            std::cerr << "Search failed for query " << query_idx << std::endl;
            continue;
        }
        
        // Extract results
        std::vector<int64_t> found_keys(k);
        std::vector<float> found_distances(k);
        size_t found_count = search_result.dump_to(found_keys.data(), found_distances.data());
        
        // Get ground truth for this query
        std::vector<int32_t> ground_truth_neighbors(k);
        for (int i = 0; i < k; ++i) {
            ground_truth_neighbors[i] = static_cast<int32_t>(
                reinterpret_cast<const int32_t*>(neighbors_data.get_vector(query_idx))[i]
            );
        }
        
        // Compute recall@k
        double recall = compute_recall_at_k(ground_truth_neighbors, found_keys, k);
        recalls.push_back(recall);
        
        // Measure search time
        auto search_duration = std::chrono::duration_cast<std::chrono::microseconds>(search_end - search_start);
        search_times.push_back(search_duration.count() / 1000.0); // Convert to ms
        
        if (query_idx < 5) { // Show first 5 results
            std::cout << "Query " << query_idx << " - Recall@10: " << std::fixed << std::setprecision(3) 
                      << recall << ", Search time: " << search_duration.count() / 1000.0 << " ms" << std::endl;
            
            std::cout << "  Top 5 results: ";
            for (int i = 0; i < std::min(5, static_cast<int>(found_count)); ++i) {
                std::cout << found_keys[i] << "(" << std::fixed << std::setprecision(3) 
                          << found_distances[i] << ") ";
            }
            std::cout << std::endl;
        }
    }
    
    // Compute statistics
    double avg_recall = 0.0;
    double avg_search_time = 0.0;
    
    for (double recall : recalls) {
        avg_recall += recall;
    }
    avg_recall /= recalls.size();
    
    for (double time : search_times) {
        avg_search_time += time;
    }
    avg_search_time /= search_times.size();
    
    std::cout << "\n=== Search Performance Summary ===" << std::endl;
    std::cout << "Average Recall@10: " << std::fixed << std::setprecision(3) << avg_recall << std::endl;
    std::cout << "Average Search Time: " << std::fixed << std::setprecision(3) << avg_search_time << " ms" << std::endl;
    
    // Test index persistence
    std::cout << "\n=== Testing Index Persistence ===" << std::endl;
    
    std::string index_filename = "mnist_index.usearch";
    if (index.save(index_filename.c_str())) {
        std::cout << "Index saved to " << index_filename << std::endl;
        
        // Try loading the index
        index_t loaded_index;
        if (loaded_index.load(index_filename.c_str())) {
            std::cout << "Index loaded successfully from " << index_filename << std::endl;
            std::cout << "Loaded index size: " << loaded_index.size() << " vectors" << std::endl;
            
            // Test search on loaded index
            const float* test_query = test_data.get_vector(0);
            auto loaded_search_result = loaded_index.search(test_query, 5);
            if (loaded_search_result) {
                std::cout << "Search on loaded index successful" << std::endl;
            }
        } else {
            std::cerr << "Failed to load index from " << index_filename << std::endl;
        }
    } else {
        std::cerr << "Failed to save index to " << index_filename << std::endl;
    }
    
    // Test exact search vs approximate search
    std::cout << "\n=== Testing Exact vs Approximate Search ===" << std::endl;
    
    const float* query_vector = test_data.get_vector(0);
    
    // Approximate search
    auto approx_start = std::chrono::high_resolution_clock::now();
    auto approx_result = index.search(query_vector, k, 0, false); // false = approximate
    auto approx_end = std::chrono::high_resolution_clock::now();
    
    // Exact search
    auto exact_start = std::chrono::high_resolution_clock::now();
    auto exact_result = index.search(query_vector, k, 0, true); // true = exact
    auto exact_end = std::chrono::high_resolution_clock::now();
    
    if (approx_result && exact_result) {
        std::vector<int64_t> approx_keys(k), exact_keys(k);
        std::vector<float> approx_distances(k), exact_distances(k);
        
        size_t approx_count = approx_result.dump_to(approx_keys.data(), approx_distances.data());
        size_t exact_count = exact_result.dump_to(exact_keys.data(), exact_distances.data());
        
        auto approx_duration = std::chrono::duration_cast<std::chrono::microseconds>(approx_end - approx_start);
        auto exact_duration = std::chrono::duration_cast<std::chrono::microseconds>(exact_end - exact_start);
        
        std::cout << "Approximate search: " << approx_duration.count() / 1000.0 << " ms" << std::endl;
        std::cout << "Exact search: " << exact_duration.count() / 1000.0 << " ms" << std::endl;
        std::cout << "Speedup: " << std::fixed << std::setprecision(2) 
                  << static_cast<double>(exact_duration.count()) / approx_duration.count() << "x" << std::endl;
        
        // Compare top result distances
        if (approx_count > 0 && exact_count > 0) {
            std::cout << "Approximate top distance: " << std::fixed << std::setprecision(6) << approx_distances[0] << std::endl;
            std::cout << "Exact top distance: " << std::fixed << std::setprecision(6) << exact_distances[0] << std::endl;
            std::cout << "Distance difference: " << std::fixed << std::setprecision(6) 
                      << std::abs(approx_distances[0] - exact_distances[0]) << std::endl;
        }
    }
    
    // Test incremental index functionality
    std::cout << "\n=== Testing Incremental Index Functionality ===" << std::endl;
    
    // Create incremental index directory
    std::string incremental_dir = "incremental_index_test";
    try {
        std::filesystem::create_directories(incremental_dir);
    } catch (const std::exception& e) {
        std::cerr << "Failed to create directory: " << e.what() << std::endl;
        incremental_dir = ".";  // Fallback to current directory
    }
    
    // Create incremental index configuration
    incremental_config_t inc_config;
    inc_config.checkpoint_threshold = 1000;  // Create checkpoint every 1000 operations
    inc_config.batch_size = 100;             // Batch size for index operations
    inc_config.max_checkpoints = 3;          // Keep last 3 checkpoints
    
    // Create incremental index
    using incremental_index_t = incremental_index_gt<float, int64_t>;
    incremental_index_t inc_index(incremental_dir, metric, config, inc_config);
    
    std::cout << "Created incremental index in directory: " << incremental_dir << std::endl;
    
    // Add some vectors to the incremental index
    const int num_test_vectors = 100;
    std::cout << "Adding " << num_test_vectors << " test vectors to incremental index..." << std::endl;
    
    for (int i = 0; i < num_test_vectors; ++i) {
        const float* vector = train_data.get_vector(i % train_data.num_vectors);
        if (!inc_index.add(i, vector)) {
            std::cerr << "Failed to add vector " << i << " to incremental index" << std::endl;
            continue;
        }
        
        if ((i + 1) % 20 == 0) {
            std::cout << "Added " << (i + 1) << " vectors to incremental index..." << std::endl;
        }
    }
    
    std::cout << "Incremental index size: " << inc_index.size() << " vectors" << std::endl;
    std::cout << "Modification count: " << inc_index.get_modification_count() << std::endl;
    
    // Test incremental save
    std::cout << "\nTesting incremental save..." << std::endl;
    auto save_result = inc_index.save_incremental();
    if (save_result) {
        std::cout << "Incremental save successful, processed " << save_result.operations_processed << " operations" << std::endl;
    } else {
        std::cerr << "Incremental save failed: " << save_result.error_message << std::endl;
    }
    
    // Test checkpoint creation
    std::cout << "\nTesting checkpoint creation..." << std::endl;
    auto checkpoint_result = inc_index.create_checkpoint(true);
    if (checkpoint_result) {
        std::cout << "Checkpoint creation successful" << std::endl;
    } else {
        std::cerr << "Checkpoint creation failed: " << save_result.error_message << std::endl;
    }
    
    // List available checkpoints
    auto checkpoints = inc_index.list_checkpoints();
    std::cout << "Available checkpoints: " << checkpoints.size() << std::endl;
    for (const auto& checkpoint : checkpoints) {
        std::cout << "  - " << checkpoint.filename 
                  << " (" << checkpoint.get_formatted_size() << ")"
                  << " created " << checkpoint.get_formatted_time() << std::endl;
    }
    
    // Test search on incremental index
    std::cout << "\nTesting search on incremental index..." << std::endl;
    const float* test_query = test_data.get_vector(0);
    auto inc_search_result = inc_index.search(test_query, 5);
    if (inc_search_result) {
        std::vector<int64_t> found_keys(5);
        std::vector<float> found_distances(5);
        size_t found_count = inc_search_result.dump_to(found_keys.data(), found_distances.data());
        std::cout << "Search on incremental index successful, found " << found_count << " results" << std::endl;
    } else {
        std::cerr << "Search on incremental index failed" << std::endl;
    }
    
    // Get recovery information
    std::cout << "\nRecovery Information:" << std::endl;
    std::cout << inc_index.get_recovery_info() << std::endl;
    
    std::cout << "\n=== Test Complete ===" << std::endl;
    return 0;
}
