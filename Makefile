# Rowseed cross-platform build Makefile (macOS & Linux)
# Windows users: run scripts/build-windows.ps1 in PowerShell.

QMAKE ?= $(shell command -v qmake6 || command -v qmake-qt5 || command -v qmake5 || command -v qmake)
JOBS  ?= $(shell nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)
BUILD_DIR ?= build
PREFIX ?= /usr/local
INSTALL_APP_DIR ?= $(HOME)/Applications

.PHONY: help macos linux test test-asan clean

help:
	@echo "Rowseed build targets:"
	@echo "  make macos      Build & bundle macOS Rowseed.app (Qt 6 preferred)"
	@echo "  make linux      Build Linux release binary in $(BUILD_DIR)/linux/rowseed"
	@echo "  make test       Run Rust MCP tests and all Qt Test suites (offscreen)"
	@echo "  make test-asan  Build and run all Qt Test suites with ASan + UBSan"
	@echo "  make clean      Remove $(BUILD_DIR)/"
	@echo ""
	@echo "Windows: run scripts/build-windows.ps1 in PowerShell."

macos:
	@QMAKE="$(QMAKE)" JOBS="$(JOBS)" BUILD_DIR="$(BUILD_DIR)/macos" INSTALL_APP_DIR="$(INSTALL_APP_DIR)" \
		./scripts/build-macos.sh

linux:
	@QMAKE="$(QMAKE)" JOBS="$(JOBS)" BUILD_DIR="$(BUILD_DIR)/linux" PREFIX="$(PREFIX)" \
		./scripts/build-linux.sh

test:
	cargo test --locked --release --manifest-path tools/mcp/Cargo.toml
	@set -eu; \
	source_dir="$$PWD"; \
	case "$(BUILD_DIR)" in /*) out_dir="$(BUILD_DIR)" ;; *) out_dir="$$source_dir/$(BUILD_DIR)" ;; esac; \
	for project in "$$source_dir"/tests/*/*.pro; do \
		suite="$$(basename "$$project" .pro)"; \
		suite_dir="$$out_dir/tests/$$suite"; \
		mkdir -p "$$suite_dir"; \
		echo "=== $$suite ==="; \
		( cd "$$suite_dir" && "$(QMAKE)" "$$project" CONFIG+=sdk_no_version_check && $(MAKE) -j$(JOBS) >/dev/null && \
		  target="$$(awk '/^TARGET[[:space:]]*=/ { print $$3; exit }' "$$project")" && \
		  QT_QPA_PLATFORM=offscreen "./$$target" ); \
	done

test-asan:
	@set -eu; \
	source_dir="$$PWD"; \
	case "$(BUILD_DIR)" in /*) out_dir="$(BUILD_DIR)" ;; *) out_dir="$$source_dir/$(BUILD_DIR)" ;; esac; \
	for project in "$$source_dir"/tests/*/*.pro; do \
		suite="$$(basename "$$project" .pro)"; \
		suite_dir="$$out_dir/tests-asan/$$suite"; \
		mkdir -p "$$suite_dir"; \
		echo "=== $$suite (ASan+UBSan) ==="; \
		( cd "$$suite_dir" && "$(QMAKE)" "$$project" CONFIG+=sdk_no_version_check \
		    "QMAKE_CXXFLAGS+=-fsanitize=address,undefined -fno-omit-frame-pointer -g" \
		    "QMAKE_LFLAGS+=-fsanitize=address,undefined" && \
		  $(MAKE) -j$(JOBS) >/dev/null && \
		  target="$$(awk '/^TARGET[[:space:]]*=/ { print $$3; exit }' "$$project")" && \
		  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
		    QT_QPA_PLATFORM=offscreen "./$$target" ); \
	done

clean:
	rm -rf "$(BUILD_DIR)"
