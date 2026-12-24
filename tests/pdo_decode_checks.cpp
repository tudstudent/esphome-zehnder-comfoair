// Pure host checks for the shared PDO wire decoder.
//
// Compiled with a plain host compiler and no ESPHome headers. Every expectation
// is a literal value; this file must not call a second decoder implementation to
// derive expected results.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "pdo_decode.h"

using zehnder_comfoair_q::PdoType;
using zehnder_comfoair_q::PdoValue;
using zehnder_comfoair_q::decode_pdo_value;
using zehnder_comfoair_q::pdo_type_size;

namespace {

int failures = 0;

void check(bool condition, const char *contract) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", contract);
        ++failures;
    }
}

constexpr uint64_t SENTINEL_RAW = 0xdeadbeefcafef00dULL;

PdoValue sentinel() {
    PdoValue value;
    value.raw = SENTINEL_RAW;
    value.is_signed = true;
    return value;
}

void expect_value(PdoType type, const std::vector<uint8_t> &data, uint64_t raw, bool is_signed,
                  const char *contract) {
    PdoValue value = sentinel();
    check(decode_pdo_value(type, data, value) && value.raw == raw && value.is_signed == is_signed,
          contract);
}

void expect_signed(PdoType type, const std::vector<uint8_t> &data, int64_t expected,
                   const char *contract) {
    PdoValue value = sentinel();
    check(decode_pdo_value(type, data, value) && value.signed_value() == expected, contract);
}

void expect_reject(PdoType type, const std::vector<uint8_t> &data, const char *contract) {
    PdoValue value = sentinel();
    check(!decode_pdo_value(type, data, value) && value.raw == SENTINEL_RAW && value.is_signed,
          contract);
}

}  // namespace

int main() {
    // The declared width is a property of the type, never of the payload length.
    check(pdo_type_size(PdoType::BOOL) == 1 && pdo_type_size(PdoType::UINT8) == 1 &&
              pdo_type_size(PdoType::INT8) == 1,
          "BOOL/UINT8/INT8 declare one byte");
    check(pdo_type_size(PdoType::UINT16) == 2 && pdo_type_size(PdoType::INT16) == 2,
          "UINT16/INT16 declare two bytes");
    check(pdo_type_size(PdoType::UINT32) == 4, "UINT32 declares four bytes");
    check(pdo_type_size(PdoType::INT64) == 8, "INT64 declares eight bytes");
    check(pdo_type_size(PdoType::NONE) == 0, "NONE declares no width");
    check(pdo_type_size(static_cast<PdoType>(7)) == 0 &&
              pdo_type_size(static_cast<PdoType>(7)) == 0 &&
              pdo_type_size(static_cast<PdoType>(254)) == 0,
          "unknown protocol codes declare no width");

    // BOOL accepts only the exact 0/1 encodings.
    expect_value(PdoType::BOOL, {0}, 0, false, "BOOL value 0 is false");
    expect_value(PdoType::BOOL, {1}, 1, false, "BOOL value 1 is true");
    expect_reject(PdoType::BOOL, {2}, "BOOL value 2 is rejected without changing output");
    expect_reject(PdoType::BOOL, {0xff}, "BOOL value 255 is rejected without changing output");

    // Unsigned widths preserve exact little-endian bits above the signed range.
    expect_value(PdoType::UINT8, {0}, 0, false, "UINT8 zero");
    expect_value(PdoType::UINT8, {0x7f}, 127, false, "UINT8 127");
    expect_value(PdoType::UINT8, {0x80}, 128, false, "UINT8 128 stays unsigned");
    expect_value(PdoType::UINT8, {0xff}, 255, false, "UINT8 maximum");
    expect_value(PdoType::UINT16, {0x34, 0x12}, 0x1234, false, "UINT16 little-endian order");
    expect_value(PdoType::UINT16, {0xff, 0xff}, 65535, false, "UINT16 maximum");
    expect_value(PdoType::UINT32, {0x78, 0x56, 0x34, 0x12}, 0x12345678ULL, false,
                 "UINT32 little-endian order");
    expect_value(PdoType::UINT32, {0, 0, 0, 0x80}, 2147483648ULL, false,
                 "UINT32 high bit stays unsigned");
    expect_value(PdoType::UINT32, {0xff, 0xff, 0xff, 0xff}, 4294967295ULL, false,
                 "UINT32 maximum");

    // Signed widths sign-extend to the full width without losing the raw bits.
    expect_signed(PdoType::INT8, {0}, 0, "INT8 zero");
    expect_signed(PdoType::INT8, {0x7f}, 127, "INT8 maximum");
    expect_signed(PdoType::INT8, {0x80}, -128, "INT8 minimum");
    expect_signed(PdoType::INT8, {0xff}, -1, "INT8 negative one");
    expect_value(PdoType::INT8, {0xff}, UINT64_MAX, true,
                 "INT8 negative one sign-extends to full width");
    expect_signed(PdoType::INT16, {0xff, 0x7f}, 32767, "INT16 maximum");
    expect_signed(PdoType::INT16, {0, 0x80}, -32768, "INT16 minimum");
    expect_signed(PdoType::INT16, {0x85, 0xff}, -123, "INT16 negative value");
    expect_value(PdoType::INT16, {0x85, 0xff}, 0xffffffffffffff85ULL, true,
                 "INT16 negative value sign-extends to full width");
    expect_signed(PdoType::INT64, {0, 0, 0, 0, 0, 0, 0, 0}, 0, "INT64 zero");
    expect_signed(PdoType::INT64, {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f}, INT64_MAX,
                  "INT64 maximum");
    expect_signed(PdoType::INT64, {0, 0, 0, 0, 0, 0, 0, 0x80}, INT64_MIN,
                  "INT64 minimum without signed overflow");
    expect_signed(PdoType::INT64, {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}, -1,
                  "INT64 negative one");
    expect_value(PdoType::INT64, {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}, UINT64_MAX,
                 true, "INT64 negative one retains all 64 bits");
    expect_value(PdoType::INT64, {0x2c, 0x01, 0, 0, 0, 0, 0, 0x80}, 0x800000000000012cULL, true,
                 "INT64 high-bit payload keeps exact bits");

    // Every declared type rejects every other width from 0 through 9.
    struct TypeWidth {
        PdoType type;
        size_t width;
    };
    const TypeWidth declared[] = {
        {PdoType::BOOL, 1},  {PdoType::UINT8, 1}, {PdoType::UINT16, 2}, {PdoType::UINT32, 4},
        {PdoType::INT8, 1},  {PdoType::INT16, 2}, {PdoType::INT64, 8},
    };
    for (const auto &entry : declared) {
        for (size_t width = 0; width <= 9; ++width) {
            if (width == entry.width)
                continue;
            expect_reject(entry.type, std::vector<uint8_t>(width, 0),
                          "declared type rejects every wrong width atomically");
        }
    }

    // NONE and unknown enum values are rejected at every length.
    for (size_t width = 0; width <= 9; ++width) {
        expect_reject(PdoType::NONE, std::vector<uint8_t>(width, 0),
                      "NONE is rejected without changing output");
        expect_reject(static_cast<PdoType>(7), std::vector<uint8_t>(width, 0),
                      "unknown code 4 is rejected without changing output");
        expect_reject(static_cast<PdoType>(7), std::vector<uint8_t>(width, 0),
                      "unknown code 7 is rejected without changing output");
        expect_reject(static_cast<PdoType>(254), std::vector<uint8_t>(width, 0),
                      "unknown code 254 is rejected without changing output");
    }

    // A successful decode replaces a previously rejected/unchanged output.
    {
        PdoValue value = sentinel();
        check(decode_pdo_value(PdoType::UINT16, {0x34, 0x12}, value) && value.raw == 0x1234 &&
                  !value.is_signed,
              "successful decode replaces prior output");
    }

    if (failures != 0) {
        std::fprintf(stderr, "%d PDO decoder check(s) failed\n", failures);
        return 1;
    }
    std::printf("PASS: pure PDO wire decoder checks\n");
    return 0;
}
