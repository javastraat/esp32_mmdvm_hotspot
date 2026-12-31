#!/bin/bash
# ESP32 MMDVM Hotspot
# Copyright (c) 2025-2026 PD2EMC and PD8JO
#
# Amateur Radio Non-Commercial License: free for licensed radio amateurs,
# no commercial use without the written consent of the authors.
# See LICENSE in the project root:
# https://github.com/javastraat/esp32_mmdvm_hotspot
#
# Firmware Build Script for ESP32 MMDVM Hotspot
# Builds both normal and beta versions with automatic version management
#

set -e  # Exit on error

# Color codes for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

# Configuration
# The version lives in its own header that only system_firmware.cpp includes: changing it recompiles
# one file + link, not the whole firmware (config.h is included by ~60 files)
VERSION_FILE="include/version.h"
NORMAL_VERSION_SUFFIX="ESP32"
BETA_VERSION_SUFFIX="ESP32_BETA"
NO_PUSH=false  # Default: push to git
NO_COMMIT=false  # Default: commit to git
NO_TFT=false     # Default: also build the TFT boards (PlatformIO env tdisplay-s3)

# PlatformIO (TFT + S3-OLED builds). Override with PIO=/path/to/pio if needed.
PIO="${PIO:-$HOME/.platformio/penv/bin/pio}"
# --disable-auto-clean: PlatformIO otherwise wipes ALL of .pio/build when its project checksum changes.
# That checksum includes every .c/.cpp/.h path under src_dir, which is the whole repo here (src_dir = .),
# so the temporary esp32_mmdvm_hotspot.ino.cpp of a running build, new libdeps or a background run from
# the VS Code extension can wipe a build that is in progress (".sconsign311.dblite: No such file or
# directory"). SCons still recompiles what changed (flags, partition CSV, sources).
PIO_RUN_OPTS="--disable-auto-clean"
# That flag only protects our own runs: a PlatformIO run started by anything else (the VS Code
# extension refreshing its IntelliSense data writes .pio/build/<env>/idedata.json) still wipes
# .pio/build when the checksum changed - which happened again on 2026-12-09 mid-build. So release
# builds use their own build folder that nothing else touches. Override with PIO_BUILD_DIR=...
PIO_BUILD_DIR="${PIO_BUILD_DIR:-.pio/release}"
export PLATFORMIO_BUILD_DIR="$(cd "$(dirname "$0")" && pwd)/$PIO_BUILD_DIR"
TFT_ENV="tdisplay-s3"
TFT_COMMERCIAL_ENV="tft-commercial"
S3OLED_ENV="s3-oled-16mb"
S3OLED_OPI_ENV="s3-oled-16mb-opi"
S3OLED_8MB_ENV="s3-oled-8mb"
S3OLED_8MB_OPI_ENV="s3-oled-8mb-opi"

# Arduino CLI settings
#FQBN="esp32:esp32:esp32s3:CDCOnBoot=cdc,CPUFreq=240,DebugLevel=none,DFUOnBoot=default,EraseFlash=none,EventsCore=1,FlashMode=qio,FlashSize=16M,JTAGAdapter=default,LoopCore=1,MSCOnBoot=default,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi,UploadMode=default,UploadSpeed=921600,USBMode=hwcdc,ZigbeeMode=default"
#BUILD_DIR="build/esp32.esp32.esp32s3"
FQBN="esp32:esp32:mmdvm:PartitionScheme=ethelite_16MB"
BUILD_DIR="build/esp32.esp32.mmdvm"

BINARY_NAME="esp32_mmdvm_hotspot.ino.bin"

# UniversalMesh by PD8JO, for the arduino-cli build: cloned once into a cache folder and checked out at a
# pinned commit. Keep UM_COMMIT the same as the UniversalMesh line in lib_deps in platformio.ini (the
# PlatformIO builds fetch it themselves). Override the folder with UM_CACHE_DIR=...
UM_REPO="https://github.com/johestephan/UniversalMesh.git"
UM_COMMIT="43b5a50fc16f27bbe4571da8c2bec10664bad48d"
UM_CACHE_DIR="${UM_CACHE_DIR:-$HOME/.cache/esp32_mmdvm_hotspot/UniversalMesh}"
# UM_DEBUG_MODE=0: UniversalMesh v2 prints debug output to Serial by default (our log console)
# UM_NO_USER_CONFIG: UniversalMesh does not auto-include a user config, so it never picks up our include/config.h
# UM_ESPNOW_RX_QUEUE_DEPTH=8: the library receive queue is 8 deep (2.1 KB internal RAM instead of 6.4 KB)
UM_BUILD_FLAGS="-DUM_DEBUG_MODE=0 -DUM_NO_USER_CONFIG -DUM_ESPNOW_RX_QUEUE_DEPTH=8"
# The core calls dns_clear_cache() without the lwIP lock, see src/system/dns_cache_guard.cpp
LINK_FLAGS="-Wl,--wrap=dns_clear_cache"

# Function to print colored output
print_info() {
    echo -e "${BLUE}[INFO]${NC} $1"
}

print_success() {
    echo -e "${GREEN}[SUCCESS]${NC} $1"
}

print_warning() {
    echo -e "${YELLOW}[WARNING]${NC} $1"
}

print_error() {
    echo -e "${RED}[ERROR]${NC} $1"
}

# Function to get current date in YYYYMMDD format
get_version_date() {
    date +%Y%m%d
}

# Function to update version in version.h
update_version() {
    local version_string="$1"
    local backup_file="${VERSION_FILE}.bak"

    print_info "Updating version to: $version_string"

    # Create backup
    cp "$VERSION_FILE" "$backup_file"

    # Update the version line
    # Comment out the non-matching version and uncomment/update the matching one
    if [[ "$version_string" == *"BETA"* ]]; then
        # Building beta version
        # 1. Comment out normal (ends with _ESP32" but NOT _ESP32_BETA"; no trailing space required)
        # 2. Uncomment and update BETA version
        sed -i.tmp \
            -e '/^#define FIRMWARE_VERSION.*_ESP32"/s/^#define/\/\/#define/' \
            -e '/FIRMWARE_VERSION.*_ESP32_BETA"/s/^\/\///' \
            -e '/FIRMWARE_VERSION.*_ESP32_BETA"/s/"[^"]*"/"'"$version_string"'"/' \
            "$VERSION_FILE"
    else
        # Building normal version
        # 1. Uncomment and update normal ESP32 version (ends with _ESP32" not _ESP32_BETA")
        # 2. Comment out BETA version
        sed -i.tmp \
            -e '/FIRMWARE_VERSION.*_ESP32"/s/^\/\///' \
            -e '/FIRMWARE_VERSION.*_ESP32"/s/"[^"]*"/"'"$version_string"'"/' \
            -e '/^#define FIRMWARE_VERSION.*_ESP32_BETA"/s/^#define/\/\/#define/' \
            "$VERSION_FILE"
    fi

    # Remove the temp file created by sed on macOS
    rm -f "${VERSION_FILE}.tmp"

    print_success "Version updated in $VERSION_FILE"
}

# Function to restore version.h from backup
restore_config() {
    if [ -f "${VERSION_FILE}.bak" ]; then
        print_info "Restoring original version.h"
        mv "${VERSION_FILE}.bak" "$VERSION_FILE"
    fi
}

# Function to clean build directory
clean_build() {
    print_info "Cleaning build directory..."
    rm -rf build 2>/dev/null || true
    print_success "Build directory cleaned"
}

# Function to fetch UniversalMesh at the pinned commit (once; later runs only check the commit)
fetch_universalmesh() {
    if ! grep -q "UniversalMesh.git#$UM_COMMIT" platformio.ini; then
        print_error "UM_COMMIT in build-firmware.sh differs from the UniversalMesh pin in platformio.ini"
        exit 1
    fi
    if [ ! -d "$UM_CACHE_DIR/.git" ]; then
        print_info "Fetching UniversalMesh into $UM_CACHE_DIR..."
        mkdir -p "$(dirname "$UM_CACHE_DIR")"
        git clone --quiet "$UM_REPO" "$UM_CACHE_DIR"
    fi
    if [ "$(git -C "$UM_CACHE_DIR" rev-parse HEAD)" != "$UM_COMMIT" ]; then
        git -C "$UM_CACHE_DIR" cat-file -e "$UM_COMMIT^{commit}" 2>/dev/null || git -C "$UM_CACHE_DIR" fetch --quiet origin
        git -C "$UM_CACHE_DIR" checkout --quiet "$UM_COMMIT"
    fi
    print_info "UniversalMesh at ${UM_COMMIT:0:7}"
}

# Function to compile firmware
compile_firmware() {
    print_info "Compiling firmware..."
    # Build date = this build: arduino-cli compiles build_info.cpp again only when its content or an
    # include changed (touch is not enough), so write the stamp it includes (src/system/build_info.h)
    echo "// $(date '+%Y-%m-%d %H:%M:%S') - written by build-firmware.sh, not in git" > src/system/build_stamp.h
    fetch_universalmesh
    arduino-cli compile --fqbn "$FQBN" . --export-binaries --verbose \
        --library "$UM_CACHE_DIR/lib/UniversalMesh" \
        --build-property "compiler.cpp.extra_flags=$UM_BUILD_FLAGS" \
        --build-property "compiler.c.elf.extra_flags=$LINK_FLAGS"
    print_success "Compilation completed"
}

# Function to copy binary to firmware directory
copy_binary() {
    local output_file="$1"

    print_info "Copying binary to $output_file"

    # Create firmware directory if it doesn't exist
    mkdir -p firmware

    # Copy the binary
    cp "${BUILD_DIR}/${BINARY_NAME}" "$output_file"

    print_success "Binary copied to $output_file"
}

# Function to build the TFT firmware (PlatformIO, same version.h version string) and copy it
build_tft() {
    local output_file="$1"
    if [ "$NO_TFT" = true ]; then
        print_warning "Skipping TFT build (--no-tft): $output_file is NOT updated"
        return
    fi
    if [ ! -x "$PIO" ]; then
        print_error "PlatformIO not found at $PIO (set PIO=..., or use --no-tft)"
        exit 1
    fi
    print_info "Compiling TFT firmware (PlatformIO env $TFT_ENV)..."
    "$PIO" run $PIO_RUN_OPTS -e "$TFT_ENV"
    mkdir -p firmware
    cp "${PIO_BUILD_DIR}/${TFT_ENV}/firmware.bin" "$output_file"
    print_success "TFT binary copied to $output_file"
    # One image for USB flashing (bootloader + partition table + app, flash at 0x0), see FLASH-TFT.md
    local factory_file="${output_file/update_tft/factory_tft}"
    cp "${PIO_BUILD_DIR}/${TFT_ENV}/firmware.factory.bin" "$factory_file"
    print_success "TFT USB flash image copied to $factory_file"
}

# Function to build the commercial 1.9" TFT hotspot firmware (PlatformIO, own board profile:
# board_tft_commercial.h - same display/modem wiring as tdisplay-s3, but with the rotary encoder
# and modem wakeup pins that board doesn't have) and copy it
build_tft_commercial() {
    local output_file="$1"
    if [ "$NO_TFT" = true ]; then
        print_warning "Skipping TFT-commercial build (--no-tft): $output_file is NOT updated"
        return
    fi
    if [ ! -x "$PIO" ]; then
        print_error "PlatformIO not found at $PIO (set PIO=..., or use --no-tft)"
        exit 1
    fi
    print_info "Compiling TFT-commercial firmware (PlatformIO env $TFT_COMMERCIAL_ENV)..."
    "$PIO" run $PIO_RUN_OPTS -e "$TFT_COMMERCIAL_ENV"
    mkdir -p firmware
    cp "${PIO_BUILD_DIR}/${TFT_COMMERCIAL_ENV}/firmware.bin" "$output_file"
    print_success "TFT-commercial binary copied to $output_file"
    local factory_file="${output_file/update_tft_commercial/factory_tft_commercial}"
    cp "${PIO_BUILD_DIR}/${TFT_COMMERCIAL_ENV}/firmware.factory.bin" "$factory_file"
    print_success "TFT-commercial USB flash image copied to $factory_file"
}

# Function to build the S3-OLED firmware (PlatformIO, same version.h version string) and copy it.
build_s3_oled() {
    local output_file="$1"
    local env="$2"
    if [ "$NO_TFT" = true ]; then
        print_warning "Skipping S3-OLED build (--no-tft): $output_file is NOT updated"
        return
    fi
    if [ ! -x "$PIO" ]; then
        print_error "PlatformIO not found at $PIO (set PIO=..., or use --no-tft)"
        exit 1
    fi
    print_info "Compiling S3-OLED firmware (PlatformIO env $env)..."
    "$PIO" run $PIO_RUN_OPTS -e "$env"
    mkdir -p firmware
    cp "${PIO_BUILD_DIR}/${env}/firmware.bin" "$output_file"
    print_success "S3-OLED binary copied to $output_file"
    # One image for USB flashing (bootloader + partition table + app, flash at 0x0)
    local factory_file="${output_file/update_s3_oled/factory_s3_oled}"
    cp "${PIO_BUILD_DIR}/${env}/firmware.factory.bin" "$factory_file"
    print_success "S3-OLED USB flash image copied to $factory_file"
}

# Function to build the S3-OLED 8 MB firmware (own update file, NOT the same bytes as the 16 MB
# build — PlatformIO's flash-size setting changes compiled ESP-IDF flash/cache driver code, not
# just upload metadata, confirmed 2026-12-07 by diffing the two: ~465 KB of ~2.58 MB differed).
build_s3_oled_8mb() {
    local output_file="$1"
    if [ "$NO_TFT" = true ]; then
        print_warning "Skipping S3-OLED 8MB build (--no-tft): $output_file is NOT updated"
        return
    fi
    if [ ! -x "$PIO" ]; then
        print_error "PlatformIO not found at $PIO (set PIO=..., or use --no-tft)"
        exit 1
    fi
    print_info "Compiling S3-OLED 8MB firmware (PlatformIO env $S3OLED_8MB_ENV)..."
    "$PIO" run $PIO_RUN_OPTS -e "$S3OLED_8MB_ENV"
    mkdir -p firmware
    cp "${PIO_BUILD_DIR}/${S3OLED_8MB_ENV}/firmware.bin" "$output_file"
    print_success "S3-OLED 8MB binary copied to $output_file"
    local factory_file="${output_file/update_s3_oled_8mb/factory_s3_oled_8mb}"
    cp "${PIO_BUILD_DIR}/${S3OLED_8MB_ENV}/firmware.factory.bin" "$factory_file"
    print_success "S3-OLED 8MB USB flash image copied to $factory_file"
}

# Function to build the USB flash image of the ETH-Elite (web flasher / esptool, flashed at 0x0):
# bootloader + partition table (PlatformIO env eth-elite) + the release app itself (the arduino-cli update file,
# so a freshly flashed device reports the same size as the update file and shows "up to date").
build_eth_factory() {
    local app_file="$1"
    local factory_file="${app_file/update/factory_eth_elite}"
    local pio_py="$HOME/.platformio/penv/bin/python"
    local esptool="$HOME/.platformio/packages/tool-esptoolpy/esptool.py"
    local boot_app0="$HOME/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin"
    local pio_dir="${PIO_BUILD_DIR}/eth-elite"
    if [ "$NO_TFT" = true ]; then
        print_warning "Skipping ETH-Elite USB image (--no-tft): $factory_file is NOT updated"
        return
    fi
    # Only the bootloader + partition table are used from this env (the app comes from arduino-cli), and
    # they don't depend on the firmware version: skip the full compile while they're newer than
    # everything they're built from. Delete ${PIO_BUILD_DIR}/eth-elite to force a rebuild.
    local need_pio=false
    for f in "$pio_dir/bootloader.bin" "$pio_dir/partitions.bin"; do
        if [ ! -f "$f" ]; then need_pio=true; fi
        for src in platformio.ini boards/ethelite_16MB.csv boards/mmdvm.json; do
            if [ "$src" -nt "$f" ]; then need_pio=true; fi
        done
    done
    if [ "$need_pio" = true ]; then
        print_info "Building ETH-Elite bootloader + partition table (PlatformIO env eth-elite)..."
        "$PIO" run $PIO_RUN_OPTS -e eth-elite
    else
        print_info "ETH-Elite bootloader + partition table up to date (no PlatformIO compile needed)"
    fi
    # Offsets from the partition table (since 2026-12-08: NVS 0x9000-0x1E000, otadata 0x1E000, app0
    # 0x20000). The old fixed 0xe000/0x10000 put the app inside NVS: web-flasher installs did not boot.
    local csv="boards/ethelite_16MB.csv"
    local ota_off app_off
    ota_off=$(awk -F, '$1 ~ /^otadata/ {gsub(/ /,"",$4); print $4}' "$csv")
    app_off=$(awk -F, '$1 ~ /^app0/ {gsub(/ /,"",$4); print $4}' "$csv")
    if [ -z "$ota_off" ] || [ -z "$app_off" ]; then
        print_error "Could not read otadata/app0 offsets from $csv - not publishing"
        exit 1
    fi
    "$pio_py" "$esptool" --chip esp32s3 merge-bin -o "$factory_file" \
        --flash-mode dio --flash-freq 80m --flash-size 16MB \
        0x0 "$pio_dir/bootloader.bin" 0x8000 "$pio_dir/partitions.bin" "$ota_off" "$boot_app0" "$app_off" "$app_file"
    # The app inside the image must be byte-identical to the update file, at app0's offset
    if ! cmp -s <(tail -c +$(( app_off + 1 )) "$factory_file") "$app_file"; then
        print_error "App in $factory_file differs from $app_file - not publishing"
        exit 1
    fi
    check_board_marker "$factory_file" "eth-elite"
    print_success "ETH-Elite USB flash image written to $factory_file"
}

# Function to check that a binary carries the expected board marker (see src/system/fw_board_check.h).
# Devices refuse a file for another board; this stops a wrong file from ever being published.
check_board_marker() {
    local file="$1"
    local board="$2"
    if LC_ALL=C grep -a -q "MMDVM-BOARD:${board};" "$file"; then
        print_success "Board marker OK: $file → $board"
    else
        print_error "Board marker MMDVM-BOARD:${board}; missing in $file - not publishing"
        exit 1
    fi
}

# Function to write version to version file
write_version_file() {
    local version_string="$1"
    local version_file="$2"

    print_info "Writing version to $version_file"

    echo "$version_string" > "$version_file"

    print_success "Version written to $version_file"
}

# Function to commit and push to git
git_commit_push() {
    local file_to_commit="$1"
    local commit_message="$2"

    print_info "Committing and pushing to git..."

    git add "$file_to_commit"

    # Check if there are changes to commit
    if git diff --cached --quiet; then
        print_warning "No changes to commit for $file_to_commit"
    else
        git commit -m "$commit_message"
        git push
        print_success "Changes committed and pushed"
    fi
}

# Function to keep the web flasher manifests (docs/manifest_*.json) on the stable version
write_flasher_manifest() {
    local version_string="$1"
    local manifest
    for manifest in docs/manifest_tft.json docs/manifest_tft_commercial.json docs/manifest_eth_elite.json docs/manifest_s3_oled_16mb.json docs/manifest_s3_oled_16mb_opi.json docs/manifest_s3_oled_8mb.json docs/manifest_s3_oled_8mb_opi.json; do
        [ -f "$manifest" ] || continue
        sed "s/\"version\": \"[^\"]*\"/\"version\": \"${version_string}\"/" "$manifest" > "$manifest.tmp" && mv "$manifest.tmp" "$manifest"
    done
    print_success "Web flasher manifests set to $version_string"
}

# Function to build normal version
build_normal() {
    local version_date=$(get_version_date)
    local version_string="${version_date}_${NORMAL_VERSION_SUFFIX}"
    local output_file="firmware/update.bin"
    local tft_file="firmware/update_tft.bin"
    local tft_commercial_file="firmware/update_tft_commercial.bin"
    local s3oled_file="firmware/update_s3_oled_16mb.bin"
    local s3oled_opi_file="firmware/update_s3_oled_16mb_opi.bin"
    local s3oled_8mb_file="firmware/update_s3_oled_8mb.bin"
    local s3oled_8mb_opi_file="firmware/update_s3_oled_8mb_opi.bin"
    local version_file="version.txt"

    echo ""
    print_info "========================================="
    print_info "Building NORMAL firmware version"
    print_info "Version: $version_string"
    print_info "========================================="
    echo ""

    # Update version in version.h
    update_version "$version_string"

    # Clean and compile
    clean_build
    compile_firmware

    # Copy binary
    copy_binary "$output_file"
    check_board_marker "$output_file" "eth-elite"
    build_eth_factory "$output_file"

    # TFT boards (own update file, same version)
    build_tft "$tft_file"
    [ "$NO_TFT" = true ] || check_board_marker "$tft_file" "$TFT_ENV"

    # Commercial TFT hotspot (own update file, same version)
    build_tft_commercial "$tft_commercial_file"
    [ "$NO_TFT" = true ] || check_board_marker "$tft_commercial_file" "$TFT_COMMERCIAL_ENV"

    # S3-OLED (own update file, same version)
    build_s3_oled "$s3oled_file" "$S3OLED_ENV"
    [ "$NO_TFT" = true ] || check_board_marker "$s3oled_file" "s3-oled-16mb"

    build_s3_oled "$s3oled_opi_file" "$S3OLED_OPI_ENV"
    [ "$NO_TFT" = true ] || check_board_marker "$s3oled_opi_file" "$S3OLED_OPI_ENV"

    # S3-OLED 8MB (own update file - NOT the same bytes as the 16MB build, see build_s3_oled_8mb)
    build_s3_oled_8mb "$s3oled_8mb_file"
    [ "$NO_TFT" = true ] || check_board_marker "$s3oled_8mb_file" "s3-oled-8mb"

    build_s3_oled "$s3oled_8mb_opi_file" "$S3OLED_8MB_OPI_ENV"
    [ "$NO_TFT" = true ] || check_board_marker "$s3oled_8mb_opi_file" "$S3OLED_8MB_OPI_ENV"

    # Write version file
    write_version_file "$version_string" "$version_file"
    [ "$NO_TFT" = true ] || write_flasher_manifest "$version_string"

    # Clean build directory
    clean_build

    # Git operations - commit both binary and version file
    if [ "$NO_COMMIT" = false ]; then
        git add "$output_file" "$version_file"
        [ "$NO_TFT" = true ] || git add "$tft_file" "${tft_file/update_tft/factory_tft}" "${output_file/update/factory_eth_elite}"
        [ "$NO_TFT" = true ] || git add "$tft_commercial_file" "${tft_commercial_file/update_tft_commercial/factory_tft_commercial}"
        [ "$NO_TFT" = true ] || git add "$s3oled_file" "${s3oled_file/update_s3_oled/factory_s3_oled}"
        [ "$NO_TFT" = true ] || git add "$s3oled_opi_file" "${s3oled_opi_file/update_s3_oled/factory_s3_oled}"
        [ "$NO_TFT" = true ] || git add "$s3oled_8mb_file" "${s3oled_8mb_file/update_s3_oled_8mb/factory_s3_oled_8mb}"
        [ "$NO_TFT" = true ] || git add "$s3oled_8mb_opi_file" "${s3oled_8mb_opi_file/update_s3_oled/factory_s3_oled}"
        [ "$NO_TFT" = true ] || git add docs/manifest_tft.json docs/manifest_tft_commercial.json docs/manifest_eth_elite.json docs/manifest_s3_oled_16mb.json docs/manifest_s3_oled_16mb_opi.json docs/manifest_s3_oled_8mb.json docs/manifest_s3_oled_8mb_opi.json
        if git diff --cached --quiet; then
            print_warning "No changes to commit for normal version"
        else
            git commit -m "Updated update files (update.bin, update_tft.bin, update_tft_commercial.bin, update_s3_oled_16mb.bin, update_s3_oled_16mb_opi.bin, update_s3_oled_8mb.bin, update_s3_oled_8mb_opi.bin) - Version: $version_string"
            if [ "$NO_PUSH" = false ]; then
                git push
                print_success "Changes committed and pushed"
            else
                print_success "Changes committed (not pushed, --no-push was specified)"
            fi
        fi
    else
        print_info "Skipping git operations (--no-commit was specified)"
    fi

    # Clean up backup file
    rm -f "${VERSION_FILE}.bak"

    print_success "Normal firmware build completed!"
}

# Function to build beta version
build_beta() {
    local version_date=$(get_version_date)
    local version_string="${version_date}_${BETA_VERSION_SUFFIX}"
    local output_file="firmware/update_beta.bin"
    local tft_file="firmware/update_tft_beta.bin"
    local tft_commercial_file="firmware/update_tft_commercial_beta.bin"
    local s3oled_file="firmware/update_s3_oled_16mb_beta.bin"
    local s3oled_opi_file="firmware/update_s3_oled_16mb_opi_beta.bin"
    local s3oled_8mb_file="firmware/update_s3_oled_8mb_beta.bin"
    local s3oled_8mb_opi_file="firmware/update_s3_oled_8mb_opi_beta.bin"
    local version_file="version_beta.txt"

    echo ""
    print_info "========================================="
    print_info "Building BETA firmware version"
    print_info "Version: $version_string"
    print_info "========================================="
    echo ""

    # Update version in version.h
    update_version "$version_string"

    # Clean and compile
    clean_build
    compile_firmware

    # Copy binary
    copy_binary "$output_file"
    check_board_marker "$output_file" "eth-elite"
    build_eth_factory "$output_file"

    # TFT boards (own update file, same version)
    build_tft "$tft_file"
    [ "$NO_TFT" = true ] || check_board_marker "$tft_file" "$TFT_ENV"

    # Commercial TFT hotspot (own update file, same version)
    build_tft_commercial "$tft_commercial_file"
    [ "$NO_TFT" = true ] || check_board_marker "$tft_commercial_file" "$TFT_COMMERCIAL_ENV"

    # S3-OLED (own update file, same version)
    build_s3_oled "$s3oled_file" "$S3OLED_ENV"
    [ "$NO_TFT" = true ] || check_board_marker "$s3oled_file" "s3-oled-16mb"

    build_s3_oled "$s3oled_opi_file" "$S3OLED_OPI_ENV"
    [ "$NO_TFT" = true ] || check_board_marker "$s3oled_opi_file" "$S3OLED_OPI_ENV"

    # S3-OLED 8MB (own update file - NOT the same bytes as the 16MB build, see build_s3_oled_8mb)
    build_s3_oled_8mb "$s3oled_8mb_file"
    [ "$NO_TFT" = true ] || check_board_marker "$s3oled_8mb_file" "s3-oled-8mb"

    build_s3_oled "$s3oled_8mb_opi_file" "$S3OLED_8MB_OPI_ENV"
    [ "$NO_TFT" = true ] || check_board_marker "$s3oled_8mb_opi_file" "$S3OLED_8MB_OPI_ENV"

    # Write version file
    write_version_file "$version_string" "$version_file"

    # Clean build directory
    clean_build

    # Git operations - commit both binary and version file
    if [ "$NO_COMMIT" = false ]; then
        git add "$output_file" "$version_file"
        [ "$NO_TFT" = true ] || git add "$tft_file" "${tft_file/update_tft/factory_tft}" "${output_file/update/factory_eth_elite}"
        [ "$NO_TFT" = true ] || git add "$tft_commercial_file" "${tft_commercial_file/update_tft_commercial/factory_tft_commercial}"
        [ "$NO_TFT" = true ] || git add "$s3oled_file" "${s3oled_file/update_s3_oled/factory_s3_oled}"
        [ "$NO_TFT" = true ] || git add "$s3oled_opi_file" "${s3oled_opi_file/update_s3_oled/factory_s3_oled}"
        [ "$NO_TFT" = true ] || git add "$s3oled_8mb_file" "${s3oled_8mb_file/update_s3_oled_8mb/factory_s3_oled_8mb}"
        [ "$NO_TFT" = true ] || git add "$s3oled_8mb_opi_file" "${s3oled_8mb_opi_file/update_s3_oled/factory_s3_oled}"
        if git diff --cached --quiet; then
            print_warning "No changes to commit for beta version"
        else
            git commit -m "Updated update files (update_beta.bin, update_tft_beta.bin, update_tft_commercial_beta.bin, update_s3_oled_16mb_beta.bin, update_s3_oled_16mb_opi_beta.bin, update_s3_oled_8mb_beta.bin, update_s3_oled_8mb_opi_beta.bin) - Version: $version_string"
            if [ "$NO_PUSH" = false ]; then
                git push
                print_success "Changes committed and pushed"
            else
                print_success "Changes committed (not pushed, --no-push was specified)"
            fi
        fi
    else
        print_info "Skipping git operations (--no-commit was specified)"
    fi

    # Clean up backup file
    rm -f "${VERSION_FILE}.bak"

    print_success "Beta firmware build completed!"
}

# Function to build both versions
build_both() {
    print_info "Building both normal and beta versions..."
    echo ""

    build_normal
    echo ""
    build_beta

    # Clean up backup file
    rm -f "${VERSION_FILE}.bak"

    echo ""
    print_success "========================================="
    print_success "All builds completed successfully!"
    print_success "========================================="
}

# Function to show usage
show_usage() {
    echo "Usage: $0 [normal|beta|both] [--no-push|--no-commit|--no-tft]"
    echo ""
    echo "Options:"
    echo "  normal      - Build normal/stable firmware version"
    echo "  beta        - Build beta firmware version"
    echo "  both        - Build both normal and beta versions (default)"
    echo "  --no-push   - Build and commit locally, but don't push to GitHub"
    echo "  --no-commit - Build and copy files only, skip all git operations"
    echo "  --no-tft    - Only the ETH-Elite (arduino-cli); update_tft*.bin / update_tft_commercial*.bin / update_s3_oled*.bin not rebuilt"
    echo ""
    echo "Each run builds the ETH-Elite (arduino-cli → update.bin / update_beta.bin), the TFT boards"
    echo "(PlatformIO env tdisplay-s3 → update_tft.bin / update_tft_beta.bin, env tft-commercial →"
    echo "update_tft_commercial.bin / update_tft_commercial_beta.bin), and the S3-OLED boards"
    echo "(s3-oled-16mb, s3-oled-16mb-opi, s3-oled-8mb and s3-oled-8mb-opi), all with the same version."
    echo ""
    echo "Examples:"
    echo "  $0                    # Build both versions and push"
    echo "  $0 normal             # Build only normal version and push"
    echo "  $0 beta               # Build only beta version and push"
    echo "  $0 both --no-push     # Build both, commit locally, don't push"
    echo "  $0 normal --no-commit # Build normal, just copy files, no git"
    echo ""
}

# Trap to ensure cleanup on error
trap 'print_error "Build failed!"; exit 1' ERR

# Parse command line arguments
BUILD_TYPE="${1:-both}"

# Check for flags in any position
for arg in "$@"; do
    if [ "$arg" = "--no-push" ]; then
        NO_PUSH=true
        print_info "Running in no-push mode: builds will be committed locally but not pushed to GitHub"
        echo ""
    elif [ "$arg" = "--no-tft" ]; then
        NO_TFT=true
        print_info "Running in no-tft mode: only the ETH-Elite firmware is built"
        echo ""
    elif [ "$arg" = "--no-commit" ]; then
        NO_COMMIT=true
        print_info "Running in no-commit mode: builds will only compile and copy files, no git operations"
        echo ""
    fi
done

# Main script logic
case "$BUILD_TYPE" in
    normal)
        build_normal
        ;;
    beta)
        build_beta
        ;;
    both)
        build_both
        ;;
    -h|--help|help)
        show_usage
        ;;
    --no-push|--no-commit)
        # If flag is the first argument, default to both
        build_both
        ;;
    *)
        print_error "Invalid option: $BUILD_TYPE"
        echo ""
        show_usage
        exit 1
        ;;
esac

exit 0
