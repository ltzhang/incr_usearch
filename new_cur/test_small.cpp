#include <iostream>
#include <vector>
#include <chrono>
#include <iomanip>

// Include the usearch headers
#include "../usearch/include/usearch/index.hpp"
#include "../usearch/include/usearch/index_dense.hpp"
#include "../usearch/include/usearch/index_plugins.hpp"

using namespace unum::usearch;

int main() {
    std::cout << "=== USearch Simple Test Program ===" << std::endl;
    
    // Create a simple test dataset
    const int num_vectors = 1000;
    const int dimension = 128;
    
    std::cout << "Creating " << num_vectors << " random vectors with dimension " << dimension << std::endl;
    
    // Generate random vectors
    std::vector<std::vector<float>> vectors(num_vectors);
    for (int i = 0; i < num_vectors; ++i) {
        vectors[i].resize(dimension);
        for (int j = 0; j < dimension; ++j) {
            vectors[i][j] = static_cast<float>(rand()) / RAND_MAX;
        }
    }
    
    // Create index configuration
    index_dense_config_t config;
    config.expansion_add = 64;
    config.expansion_search = 32;
    config.enable_key_lookups = true;
    
    // Create the metric
    metric_punned_t metric = metric_punned_t::builtin(dimension, metric_kind_t::l2sq_k, scalar_kind_t::f32_k);
    
    // Create the index
    using index_t = index_dense_gt<int64_t, uint32_t>;
    auto index_result = index_t::make(metric, config);
    if (!index_result) {
        std::cerr << "Failed to create index: " << index_result.error.what() << std::endl;
        return 1;
    }
    index_t index = std::move(index_result);
    
    // Reserve space
    if (!index.try_reserve(num_vectors)) {
        std::cerr << "Failed to reserve space" << std::endl;
        return 1;
    }
    
    std::cout << "Adding vectors to index..." << std::endl;
    
    // Add vectors
    for (int i = 0; i < num_vectors; ++i) {
        if (!index.add(i, vectors[i].data())) {
            std::cerr << "Failed to add vector " << i << std::endl;
            return 1;
        }
    }
    
    std::cout << "Index size: " << index.size() << " vectors" << std::endl;
    
    // Test search
    std::cout << "Testing search..." << std::endl;
    
    const float* query_vector = vectors[0].data();
    const int k = 5;
    
    auto search_result = index.search(query_vector, k);
    if (!search_result) {
        std::cerr << "Search failed" << std::endl;
        return 1;
    }
    
    // Extract results
    std::vector<int64_t> found_keys(k);
    std::vector<float> found_distances(k);
    size_t found_count = search_result.dump_to(found_keys.data(), found_distances.data());
    
    std::cout << "Found " << found_count << " nearest neighbors:" << std::endl;
    for (size_t i = 0; i < found_count; ++i) {
        std::cout << "  " << i + 1 << ". Vector " << found_keys[i] 
                  << " (distance: " << found_distances[i] << ")" << std::endl;
    }
    
    // Test exact vs approximate search
    std::cout << "\nComparing exact vs approximate search..." << std::endl;
    
    auto approx_start = std::chrono::high_resolution_clock::now();
    auto approx_result = index.search(query_vector, k, 0, false); // approximate
    auto approx_end = std::chrono::high_resolution_clock::now();
    
    auto exact_start = std::chrono::high_resolution_clock::now();
    auto exact_result = index.search(query_vector, k, 0, true); // exact
    auto exact_end = std::chrono::high_resolution_clock::now();
    
    auto approx_duration = std::chrono::duration_cast<std::chrono::microseconds>(approx_end - approx_start);
    auto exact_duration = std::chrono::duration_cast<std::chrono::microseconds>(exact_end - exact_start);
    
    std::cout << "Approximate search: " << approx_duration.count() / 1000.0 << " ms" << std::endl;
    std::cout << "Exact search: " << exact_duration.count() / 1000.0 << " ms" << std::endl;
    std::cout << "Speedup: " << std::fixed << std::setprecision(2) 
              << static_cast<double>(exact_duration.count()) / approx_duration.count() << "x" << std::endl;
    
    std::cout << "\n=== Test Complete ===" << std::endl;
    return 0;
}
