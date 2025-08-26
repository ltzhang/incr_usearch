# Makefile for USearch test program
# Compiler and flags
CXX = g++
CXXFLAGS = -std=c++17 -O3 -march=native -Wall -Wextra -pedantic
CXXFLAGS += -I. -I../usearch/fp16/include -I../usearch/stringzilla/include -I../usearch/simsimd/include
CXXFLAGS += -DUSEARCH_USE_OPENMP=0

# Target executable
TARGET = test_usearch

# Source files
SOURCES = test_usearch.cpp
SIMPLE_SOURCES = test_small.cpp
INCREMENTAL_SOURCES = test_incremental.cpp
VALIDATION_SOURCES = test_incremental_validation.cpp
FULL_VALIDATION_SOURCES = test_full_validation.cpp

# Object files
OBJECTS = $(SOURCES:.cpp=.o)
SIMPLE_OBJECTS = $(SIMPLE_SOURCES:.cpp=.o)
INCREMENTAL_OBJECTS = $(INCREMENTAL_SOURCES:.cpp=.o)
VALIDATION_OBJECTS = $(VALIDATION_SOURCES:.cpp=.o)
FULL_VALIDATION_OBJECTS = $(FULL_VALIDATION_SOURCES:.cpp=.o)

# Target executables
TARGET = test_usearch
SIMPLE_TARGET = test_small
INCREMENTAL_TARGET = test_incremental
VALIDATION_TARGET = test_incremental_validation
FULL_VALIDATION_TARGET = test_full_validation

# Default target
all: $(TARGET) $(SIMPLE_TARGET) $(INCREMENTAL_TARGET) $(VALIDATION_TARGET) $(FULL_VALIDATION_TARGET)

# Build the main test executable
$(TARGET): $(OBJECTS)
	$(CXX) $(OBJECTS) -o $(TARGET) $(CXXFLAGS)

# Build the simple test executable
$(SIMPLE_TARGET): $(SIMPLE_OBJECTS)
	$(CXX) $(SIMPLE_OBJECTS) -o $(SIMPLE_TARGET) $(CXXFLAGS)

# Build the incremental test executable
$(INCREMENTAL_TARGET): $(INCREMENTAL_OBJECTS)
	$(CXX) $(INCREMENTAL_OBJECTS) -o $(INCREMENTAL_TARGET) $(CXXFLAGS)

# Build the validation test executable
$(VALIDATION_TARGET): $(VALIDATION_OBJECTS)
	$(CXX) $(VALIDATION_OBJECTS) -o $(VALIDATION_TARGET) $(CXXFLAGS)

# Build the full validation test executable
$(FULL_VALIDATION_TARGET): $(FULL_VALIDATION_OBJECTS)
	$(CXX) $(FULL_VALIDATION_OBJECTS) -o $(FULL_VALIDATION_TARGET) $(CXXFLAGS)

# Compile source files to object files
%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Clean build artifacts
clean:
	rm -f $(OBJECTS) $(SIMPLE_OBJECTS) $(INCREMENTAL_OBJECTS) $(VALIDATION_OBJECTS) $(FULL_VALIDATION_OBJECTS) $(TARGET) $(SIMPLE_TARGET) $(INCREMENTAL_TARGET) $(VALIDATION_TARGET) $(FULL_VALIDATION_TARGET) *.usearch
	rm -rf incremental_test_index validation_*_index full_validation_*

# Install dependencies (if needed)
install-deps:
	# No external dependencies needed - usearch is header-only

# Run the main test program
run: $(TARGET)
	./$(TARGET)

# Run the simple test program
run-simple: $(SIMPLE_TARGET)
	./$(SIMPLE_TARGET)

# Run the incremental test program
run-incremental: $(INCREMENTAL_TARGET)
	./$(INCREMENTAL_TARGET)

# Run the validation test program
run-validation: $(VALIDATION_TARGET)
	./$(VALIDATION_TARGET)

# Run the full validation test program
run-full-validation: $(FULL_VALIDATION_TARGET)
	./$(FULL_VALIDATION_TARGET)

# Debug build
debug: CXXFLAGS += -g -DDEBUG
debug: $(TARGET)

# Release build
release: CXXFLAGS += -DNDEBUG
release: $(TARGET)

# Show help
help:
	@echo "Available targets:"
	@echo "  all         - Build both test programs (default)"
	@echo "  test_usearch - Build the main MNIST test program"
	@echo "  test_small  - Build the simple test program"
	@echo "  clean       - Remove build artifacts"
	@echo "  run         - Build and run the main test program"
	@echo "  run-simple  - Build and run the simple test program"
	@echo "  debug       - Build with debug symbols"
	@echo "  release     - Build optimized release version"
	@echo "  help        - Show this help message"
	@echo ""
	@echo "Usage:"
	@echo "  make        # Build the program"
	@echo "  make run    # Build and run"
	@echo "  make clean  # Clean build files"

.PHONY: all clean install-deps run debug release help
