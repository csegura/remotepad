# Linux build: thin wrapper around CMake (the relay client needs IXWebSocket and
# mbedTLS, which CMake fetches). Windows uses the CMake presets directly.

BUILD_DIR := build
DEPS_DIR := deps

# Embed client files into the binary (set to 0 to serve from filesystem)
EMBED_CLIENT ?= 1

CMAKE_FLAGS := -DCMAKE_BUILD_TYPE=Release \
               -DEMBED_CLIENT=$(if $(filter 1,$(EMBED_CLIENT)),ON,OFF)

USOCKETS_DIR := $(DEPS_DIR)/uSockets
UWEBSOCKETS_DIR := $(DEPS_DIR)/uWebSockets
NLOHMANN_DIR := $(DEPS_DIR)/json

.PHONY: all clean distclean deps

all: deps
	cmake -S . -B $(BUILD_DIR) $(CMAKE_FLAGS)
	cmake --build $(BUILD_DIR) -j$$(nproc)
	@echo "Build complete: $(BUILD_DIR)/remotepad"

# Fetch dependencies
deps: $(USOCKETS_DIR) $(UWEBSOCKETS_DIR) $(NLOHMANN_DIR)

$(USOCKETS_DIR):
	@mkdir -p $(DEPS_DIR)
	@echo "Fetching uSockets..."
	git clone --depth 1 --branch v0.8.8 https://github.com/uNetworking/uSockets.git $(USOCKETS_DIR)

$(UWEBSOCKETS_DIR):
	@mkdir -p $(DEPS_DIR)
	@echo "Fetching uWebSockets..."
	git clone --depth 1 --branch v20.70.0 https://github.com/uNetworking/uWebSockets.git $(UWEBSOCKETS_DIR)

$(NLOHMANN_DIR):
	@mkdir -p $(DEPS_DIR)
	@echo "Fetching nlohmann/json..."
	git clone --depth 1 --branch v3.11.3 https://github.com/nlohmann/json.git $(NLOHMANN_DIR)

clean:
	rm -rf $(BUILD_DIR)

distclean: clean
	rm -rf $(DEPS_DIR)
