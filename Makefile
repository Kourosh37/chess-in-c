BUILD_DIR ?= build
CMAKE ?= cmake
CTEST ?= ctest

all:
	$(CMAKE) -S . -B "$(BUILD_DIR)"
	$(CMAKE) --build "$(BUILD_DIR)"

test: all
	$(CTEST) --test-dir "$(BUILD_DIR)" --output-on-failure

clean:
	$(CMAKE) --build "$(BUILD_DIR)" --target clean

.PHONY: all test clean
