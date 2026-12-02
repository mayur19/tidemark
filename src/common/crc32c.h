#pragma once

#include <cstddef>
#include <cstdint>

namespace tidemark {

// CRC-32C (Castagnoli), plain table-driven software version.
uint32_t crc32c(const uint8_t* data, size_t n, uint32_t crc = 0);

}  // namespace tidemark
