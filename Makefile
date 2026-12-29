PREFIX ?= $(HOME)/.local
BUILD_DIR ?= build-local
ARCH := $(shell dpkg --print-architecture)
PACKAGE := waysaver_$(ARCH).deb

.PHONY: all install test deb
all:
	cmake -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$(PREFIX)"
	cmake --build $(BUILD_DIR) --parallel

install: all
	cmake --install $(BUILD_DIR)

test:
	cmake -S . -B build-test -DWAYSAVER_TESTS=ON -DCMAKE_BUILD_TYPE=Debug
	cmake --build build-test --parallel
	ctest --test-dir build-test --output-on-failure

deb:
	cmake -S . -B build-deb -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
	cmake --build build-deb --parallel
	umask 022 && cpack --config build-deb/CPackConfig.cmake -G DEB -B dist \
	    $(if $(DEB_VERSION),-D "CPACK_DEBIAN_PACKAGE_VERSION=$(DEB_VERSION)")
	cd dist && sha256sum $(PACKAGE) > $(PACKAGE).sha256
