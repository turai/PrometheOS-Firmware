# PrometheOS: the XBE (RXDK), the boot bank (oxos) and the flash images, on Linux.
#
#   cmake -B out/build -DPROMETHEOS_TARGETS="Modxo;Tools"
#   cmake --build out/build            -> out/build/dist/
#
# BUILDING.md says what has to be installed.
cmake_minimum_required(VERSION 3.24)
project(PrometheOS LANGUAGES NONE)

set(ALL_TARGETS Modxo Tools Aladdin1mb Aladdin2mb Xenium Xecuter Xchanger Smartxx SmartxxOpx Dummy)
set(ALL_MODXO_BOARDS official_pico official_pico2 official_picow rp2040_zero_tiny yd_rp2040 xiao_rp2040)

set(PROMETHEOS_TARGETS "Modxo;Tools" CACHE STRING "What to build: all, or any of ${ALL_TARGETS} (Dummy: an image for xemu)")
set(PROMETHEOS_MODXO_BOARDS "all" CACHE STRING "Modxo: the boards to make images for: all, none, or any of ${ALL_MODXO_BOARDS}")
set(PROMETHEOS_MODXO_FIRMWARE "" CACHE FILEPATH "Modxo: a firmware .bin of your own to make an image with, too")
set(PROMETHEOS_MODXO_CHIP "rp2040" CACHE STRING "Modxo: the chip of PROMETHEOS_MODXO_FIRMWARE (rp2040, rp2350)")
set(PROMETHEOS_SPLASH "${CMAKE_SOURCE_DIR}/oxos/splash.svg" CACHE FILEPATH "The boot splash (SVG; see tools/svg_splash.py in oxos for what it may hold)")
option(PROMETHEOS_SERIAL "The kernel logs to the debug serial port" OFF)
set(RXDK_ROOT "${CMAKE_SOURCE_DIR}/out/rxdk" CACHE PATH "RXDK, in a folder named rxdk; fetched if it is not there")
set(OXOS_LLVM "" CACHE PATH "The bin folder of LLVM 21 for oxos (empty: found on the PATH)")
set(WHIPLASH_SOURCE "" CACHE PATH "A cerbios-whiplash checkout for the official_picow firmware, to use instead of fetching its main branch")
set(OXOS_SOURCE "" CACHE PATH "An oxos checkout with oxos/title-in-flash.patch applied, to use instead of fetching one")

set(OXOS_COMMIT 1cac0acb2279fe6a6d4421fefef3fc50f2158307)
set(MODXO_RELEASE V1.0.17)
set(MODXO_HASH_official_pico b60d7278a626bff2433c0582f218811d5c453d66f237c7cac8f1dc3aebd30024)
set(MODXO_HASH_official_pico2 7c4c64e6f6e2357e17cfb932b33d221350a4ed1c430d90a1c691934e069fb678)
set(MODXO_HASH_rp2040_zero_tiny 3300b84080137085d6256db039794fdff6d9ce05f96b4853d4488160e9bd648a)
set(MODXO_HASH_yd_rp2040 fd1dc31a273d930f6e6fd03899327b0e0b352d989c43e7c30095ed5340765332)
set(MODXO_HASH_xiao_rp2040 d83646f564029399cb9cc7e97c747a30e9df959f278f873520515137324750a7)

# --- Options

function(check_list option all)
  foreach(name IN LISTS ${option}_LIST)
    if(NOT name IN_LIST ${all})
      list(JOIN ${all} ", " known)
      message(FATAL_ERROR "${option}: ${name} is not one of ${known}")
    endif()
  endforeach()
endfunction()

set(PROMETHEOS_TARGETS_LIST ${PROMETHEOS_TARGETS})
if(PROMETHEOS_TARGETS STREQUAL "all")
  set(PROMETHEOS_TARGETS_LIST ${ALL_TARGETS})
endif()
check_list(PROMETHEOS_TARGETS ALL_TARGETS)
find_program(NIX nix)
set(PROMETHEOS_MODXO_BOARDS_LIST ${PROMETHEOS_MODXO_BOARDS})
if(PROMETHEOS_MODXO_BOARDS STREQUAL "all")
  set(PROMETHEOS_MODXO_BOARDS_LIST ${ALL_MODXO_BOARDS})
  if(NOT NIX)
    list(REMOVE_ITEM PROMETHEOS_MODXO_BOARDS_LIST official_picow)
    message(STATUS "No Nix: leaving out the official_picow image, whose firmware is built with it")
  endif()
elseif(PROMETHEOS_MODXO_BOARDS STREQUAL "none")
  set(PROMETHEOS_MODXO_BOARDS_LIST)
endif()
check_list(PROMETHEOS_MODXO_BOARDS ALL_MODXO_BOARDS)

set(source "${CMAKE_SOURCE_DIR}/PrometheOSXbe/PrometheOSXbe")
if(NOT EXISTS "${source}/xppSecrets.h")
  message(STATUS "No xppSecrets.h (README.md): XPP wireless adapters will not work in this build")
endif()
if(NOT EXISTS "${RXDK_ROOT}/tools/Rxdk.Cli")
  message(STATUS "Fetching RXDK into ${RXDK_ROOT}")
  execute_process(COMMAND "${CMAKE_SOURCE_DIR}/cmake/install-rxdk.sh" "${RXDK_ROOT}" COMMAND_ERROR_IS_FATAL ANY)
endif()
set(RXDK_CLI "${RXDK_ROOT}/tools/Rxdk.Cli")

set(dist "${CMAKE_BINARY_DIR}/dist")
file(MAKE_DIRECTORY "${dist}")

# --- The packer, and the web pages it minifies into headers for the XBE

find_program(CARGO cargo REQUIRED)
set(packer "${CMAKE_BINARY_DIR}/packer/release/prom-pack")
file(GLOB packer_sources CONFIGURE_DEPENDS packer/src/*.rs)
add_custom_command(
  OUTPUT "${packer}"
  COMMAND "${CARGO}" build --release --locked --manifest-path "${CMAKE_SOURCE_DIR}/packer/Cargo.toml" --target-dir "${CMAKE_BINARY_DIR}/packer"
  DEPENDS ${packer_sources} packer/Cargo.toml packer/Cargo.lock
  COMMENT "Building the packer"
  VERBATIM)

set(web_source "${CMAKE_SOURCE_DIR}/PrometheOSUtility/PrometheOSWeb/wwwroot")
set(web "${CMAKE_BINARY_DIR}/web")
file(GLOB web_files CONFIGURE_DEPENDS "${web_source}/*")
add_custom_command(
  OUTPUT "${web}.stamp"
  COMMAND "${packer}" web --in "${web_source}" --out "${web}"
  COMMAND "${CMAKE_COMMAND}" -E touch "${web}.stamp"
  DEPENDS "${packer}" ${web_files}
  COMMENT "Minifying the web pages"
  VERBATIM)

# --- The XBEs. Each variant is built in a folder of links to the sources, as RXDK writes its objects into the project. Assets/Web links to the
# pages minified above, not to the headers in the repository, which are for the Visual Studio build.

file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${source}/*.cpp" "${source}/*.c" "${source}/*.h" "${source}/*.xpr" "${source}/rxdk.project.json")
file(GLOB entries CONFIGURE_DEPENDS RELATIVE "${source}" "${source}/*")
list(FILTER entries EXCLUDE REGEX "^(out|Assets|Debug.*|Release.*)$")
file(GLOB assets CONFIGURE_DEPENDS RELATIVE "${source}" "${source}/Assets/*")
list(REMOVE_ITEM assets Assets/Web)
cmake_path(GET RXDK_ROOT PARENT_PATH rxdk_data_home)

function(add_xbe variant result)
  set(project "${CMAKE_BINARY_DIR}/xbe/${variant}")
  file(MAKE_DIRECTORY "${project}")
  if(IS_SYMLINK "${project}/Assets")
    file(REMOVE "${project}/Assets")
  endif()
  file(MAKE_DIRECTORY "${project}/Assets")
  foreach(entry IN LISTS entries assets)
    if(entry MATCHES "[.]xpr$")  # RXDK embeds only as many bytes as the link is long, not the whole file
      if(IS_SYMLINK "${project}/${entry}")
        file(REMOVE "${project}/${entry}")
      endif()
      configure_file("${source}/${entry}" "${project}/${entry}" COPYONLY)
    else()
      file(CREATE_LINK "${source}/${entry}" "${project}/${entry}" SYMBOLIC)
    endif()
  endforeach()
  file(CREATE_LINK "${web}" "${project}/Assets/Web" SYMBOLIC)
  add_custom_command(
    OUTPUT "${project}/out/PrometheOSXbe.xbe"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${project}/out"
    COMMAND "${CMAKE_COMMAND}" -E env "XDG_DATA_HOME=${rxdk_data_home}" DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1 DOTNET_CLI_TELEMETRY_OPTOUT=1
            "${CMAKE_COMMAND}" "-DLOG=${CMAKE_BINARY_DIR}/xbe-${variant}.log" -P "${CMAKE_SOURCE_DIR}/cmake/run-logged.cmake" --
            "${RXDK_CLI}" build --project-root "${project}" --configuration "Release-${variant}"
    DEPENDS ${sources} "${web}.stamp"
    COMMENT "Building the ${variant} XBE"
    VERBATIM)
  set(${result} "${project}/out/PrometheOSXbe.xbe" PARENT_SCOPE)
endfunction()

# --- The boot bank, which every image needs

set(images ${PROMETHEOS_TARGETS_LIST})
list(REMOVE_ITEM images Tools)
if(images)
  if(OXOS_LLVM)
    set(llvm_hints PATHS "${OXOS_LLVM}" NO_DEFAULT_PATH)
  else()
    set(llvm_hints HINTS /usr/lib/llvm-21/bin)
  endif()
  # oxos wants its LLVM in one folder. Its checks also call nm, which has to read Windows objects: not every distribution's binutils does.
  set(oxos_llvm "${CMAKE_BINARY_DIR}/oxos-llvm")
  file(MAKE_DIRECTORY "${oxos_llvm}")
  foreach(tool IN ITEMS clang clang++ lld-link ld.lld llvm-nm llvm-objcopy llvm-objdump)
    find_program(OXOS_TOOL_${tool} ${tool} ${llvm_hints} REQUIRED)
    file(CREATE_LINK "${OXOS_TOOL_${tool}}" "${oxos_llvm}/${tool}" SYMBOLIC)
  endforeach()
  file(CREATE_LINK "${OXOS_TOOL_llvm-nm}" "${oxos_llvm}/nm" SYMBOLIC)
  execute_process(COMMAND "${oxos_llvm}/clang" -dumpversion OUTPUT_VARIABLE llvm_version OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
  if(NOT llvm_version MATCHES "^21[.]")
    message(FATAL_ERROR "oxos needs LLVM 21; ${OXOS_TOOL_clang} is ${llvm_version}. Set OXOS_LLVM to the bin folder of LLVM 21")
  endif()
  find_program(MAKE_PROGRAM NAMES gmake make REQUIRED)

  set(oxos_patch "${CMAKE_SOURCE_DIR}/oxos/title-in-flash.patch")
  set(oxos_fetch "${CMAKE_SOURCE_DIR}/cmake/fetch-oxos.cmake")
  set(oxos_depends)
  set(oxos "${OXOS_SOURCE}")
  if(NOT oxos)
    set(oxos "${CMAKE_BINARY_DIR}/oxos")
    add_custom_command(
      OUTPUT "${CMAKE_BINARY_DIR}/oxos.stamp"
      COMMAND "${CMAKE_COMMAND}" "-DDIR=${oxos}" -DCOMMIT=${OXOS_COMMIT} "-DPATCH=${oxos_patch}" "-DSTAMP=${CMAKE_BINARY_DIR}/oxos.stamp"
              -P "${oxos_fetch}"
      DEPENDS "${oxos_patch}" "${oxos_fetch}"
      COMMENT "Fetching oxos ${OXOS_COMMIT}"
      VERBATIM)
    set(oxos_depends "${CMAKE_BINARY_DIR}/oxos.stamp")
  endif()
  if(PROMETHEOS_SERIAL)
    set(serial 1)
  else()
    set(serial 0)
  endif()
  set(boot "${CMAKE_BINARY_DIR}/oxos_256k_serial${serial}.bin")
  include(ProcessorCount)
  ProcessorCount(jobs)
  set(oxos_out "${oxos}/build/kernel/prometheos_serial${serial}")
  add_custom_command(
    OUTPUT "${boot}"
    COMMAND "${CMAKE_COMMAND}" -E env "PATH=${oxos_llvm}:$ENV{PATH}" --unset=MAKEFLAGS --unset=MAKELEVEL
            "${CMAKE_COMMAND}" "-DLOG=${CMAKE_BINARY_DIR}/oxos.log" -P "${CMAKE_SOURCE_DIR}/cmake/run-logged.cmake" --
            "${MAKE_PROGRAM}" -j${jobs} -C "${oxos}/kernel" "LLVM=${oxos_llvm}" SELFTEST=0 SERIAL=${serial} "SPLASH=${PROMETHEOS_SPLASH}"
            "BUILD=../build/kernel/prometheos_serial${serial}" bios_256k
    COMMAND "${CMAKE_COMMAND}" -E copy "${oxos_out}/bios_256k.bin" "${boot}"
    DEPENDS ${oxos_depends} "${PROMETHEOS_SPLASH}"
    COMMENT "Building the oxos boot bank"
    VERBATIM)
endif()

# --- Modxo for the Pico W, with Bluetooth pads: from cerbios-whiplash, which builds it with Nix

macro(add_picow_firmware)
  if(NOT NIX)
    message(FATAL_ERROR "The official_picow firmware is built with Nix (nix), which is not on the PATH")
  endif()
  set(whiplash "${WHIPLASH_SOURCE}")
  set(whiplash_depends)
  if(NOT whiplash)
    set(whiplash "${CMAKE_BINARY_DIR}/whiplash")
    set(whiplash_depends "${whiplash}/modxo/build.sh")
    add_custom_command(
      OUTPUT "${whiplash_depends}"
      COMMAND "${CMAKE_COMMAND}" -E rm -rf "${whiplash}"
      COMMAND git clone -q --depth 1 https://github.com/turai/cerbios-whiplash.git "${whiplash}"
      COMMENT "Fetching cerbios-whiplash"
      VERBATIM)
  endif()
  set(picow "${whiplash}/modxo/build/out")
  set(certificates)
  if(DEFINED ENV{NIX_SSL_CERT_FILE})
    set(certificates "NIX_SSL_CERT_FILE=$ENV{NIX_SSL_CERT_FILE}")
  endif()
  # In a clean environment: what nix-shell sets for this build would get into that one.
  add_custom_command(
    OUTPUT "${picow}/modxo_official_picow.bin" "${picow}/btpad_radio.uf2"
    COMMAND env -i "HOME=$ENV{HOME}" "PATH=$ENV{PATH}" ${certificates}
            "${CMAKE_COMMAND}" "-DLOG=${CMAKE_BINARY_DIR}/picow.log" -P "${CMAKE_SOURCE_DIR}/cmake/run-logged.cmake" --
            "${whiplash}/modxo/build.sh" official_picow
    DEPENDS ${whiplash_depends}
    COMMENT "Building Modxo for the Pico W"
    VERBATIM)
endmacro()

# --- What goes into dist/

set(outputs)

function(add_image layout name xbe) # name: of the image; the rest: options for the packer
  set(files "${dist}/${name}.bin")
  if(layout STREQUAL modxo)
    list(APPEND files "${dist}/${name}.uf2")
    list(APPEND ARGN --uf2 "${dist}/${name}.uf2")
  endif()
  add_custom_command(
    OUTPUT ${files}
    COMMAND "${packer}" image --layout ${layout} --boot "${boot}" --xbe "${xbe}" --out "${dist}/${name}.bin" ${ARGN}
    DEPENDS "${packer}" "${boot}" "${xbe}" ${image_firmware}
    COMMENT "Packing ${name}"
    VERBATIM)
  set(outputs ${outputs} ${files} PARENT_SCOPE)
endfunction()

foreach(variant IN LISTS PROMETHEOS_TARGETS_LIST)
  set(image_firmware)
  add_xbe(${variant} xbe)
  string(TOLOWER ${variant} name)
  add_custom_command(
    OUTPUT "${dist}/prometheos-${name}.xbe"
    COMMAND "${CMAKE_COMMAND}" -E copy "${xbe}" "${dist}/prometheos-${name}.xbe"
    DEPENDS "${xbe}"
    VERBATIM)
  list(APPEND outputs "${dist}/prometheos-${name}.xbe")
  if(variant STREQUAL "Dummy")
    add_image(xemu prometheos-xemu "${xbe}")
  elseif(variant STREQUAL "Modxo")
    foreach(board IN LISTS PROMETHEOS_MODXO_BOARDS_LIST)
      set(firmware "${CMAKE_BINARY_DIR}/modxo/${MODXO_RELEASE}/${board}.bin")
      set(radio)
      if(board STREQUAL "official_picow")
        add_picow_firmware()
        set(firmware "${picow}/modxo_official_picow.bin")
        set(radio --radio "${picow}/btpad_radio.uf2")
      elseif(NOT EXISTS "${firmware}")
        message(STATUS "Fetching the Modxo ${MODXO_RELEASE} firmware for ${board}")
        file(DOWNLOAD "https://github.com/Team-Resurgent/Modxo/releases/download/${MODXO_RELEASE}/modxo_${board}.bin" "${firmware}"
             EXPECTED_HASH SHA256=${MODXO_HASH_${board}})
      endif()
      set(chip rp2040)
      if(board MATCHES "pico2$")
        set(chip rp2350)
      endif()
      string(REPLACE _ - suffix ${board})
      set(image_firmware "${firmware}")
      add_image(modxo prometheos-modxo-${suffix} "${xbe}" --modxo "${firmware}" --chip ${chip} ${radio})
    endforeach()
    if(PROMETHEOS_MODXO_FIRMWARE)
      set(image_firmware "${PROMETHEOS_MODXO_FIRMWARE}")
      add_image(modxo prometheos-modxo-custom "${xbe}" --modxo "${PROMETHEOS_MODXO_FIRMWARE}" --chip ${PROMETHEOS_MODXO_CHIP})
    endif()
  elseif(NOT variant STREQUAL "Tools")
    add_image(${name} prometheos-${name} "${xbe}")
  endif()
endforeach()

add_custom_target(prometheos ALL DEPENDS ${outputs})
list(JOIN PROMETHEOS_TARGETS_LIST ", " shown)
message(STATUS "PrometheOS: ${shown}; the files go to ${dist}")
