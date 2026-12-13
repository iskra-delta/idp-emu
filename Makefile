.PHONY: all configure build stage clean test

BUILD_DIR := tests/dump/build
BIN_DIR := bin

all: build

configure:
	cmake -S . -B $(BUILD_DIR)

build: configure
	+cmake --build $(BUILD_DIR)
	cmake -E remove_directory $(abspath $(BIN_DIR))
	cmake --install $(BUILD_DIR) --prefix $(abspath $(BIN_DIR))

stage: build

clean:
	rm -rf $(BUILD_DIR) $(BIN_DIR)

test: build
	cd $(BUILD_DIR) && ctest --output-on-failure
