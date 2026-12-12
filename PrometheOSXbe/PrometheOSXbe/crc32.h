#pragma once

#include "xboxinternals.h"

class crc32 {
  public:
    static uint32_t calculate(const uint8_t* buffer, uint32_t size);
    static uint32_t calculate(uint32_t fileHandle);
    // Continues a running CRC: start with 0xFFFFFFFF and invert the result.
    static void update(const uint8_t* buffer, uint32_t size, uint32_t& crc);

  private:
    static void calculate(const uint8_t* buffer, uint32_t size, uint32_t& crc);
};
