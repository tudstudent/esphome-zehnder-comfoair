// Pure host checks for the shared wire representation decoder.
//
// Compiled with a plain host compiler and no ESPHome headers. Every expectation
// is a literal value; this file must not call a second decoder implementation to
// derive expected results.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "representation.h"

using zehnder_comfoair_q::DecodeStatus;
using zehnder_comfoair_q::Representation;
using zehnder_comfoair_q::RepresentationValue;
using zehnder_comfoair_q::WireValue;
using zehnder_comfoair_q::decode_representation;
using zehnder_comfoair_q::representation_is_fixed_width;
using zehnder_comfoair_q::representation_is_signed;
using zehnder_comfoair_q::representation_is_text;
using zehnder_comfoair_q::representation_known;
using zehnder_comfoair_q::representation_supported;
using zehnder_comfoair_q::representation_value_fits;
using zehnder_comfoair_q::representation_width;

namespace {

int failures = 0;

void check(bool condition, const char *contract) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", contract);
        ++failures;
    }
}

constexpr uint64_t SENTINEL_RAW = 0xdeadbeefcafef00dULL;
const uint8_t SENTINEL_BYTE = 0x5a;

RepresentationValue sentinel_value() {
    RepresentationValue value;
    value.representation = Representation::INT64;
    value.numeric.raw = SENTINEL_RAW;
    value.numeric.is_signed = true;
    value.encoded = &SENTINEL_BYTE;
    value.encoded_length = 17;
    value.text_length = 9;
    return value;
}

bool same_sentinel(const RepresentationValue &value) {
    return value.representation == Representation::INT64 && value.numeric.raw == SENTINEL_RAW &&
           value.numeric.is_signed && value.encoded == &SENTINEL_BYTE && value.encoded_length == 17 &&
           value.text_length == 9;
}

void expect_value(Representation representation, const std::vector<uint8_t> &data, uint64_t raw,
                  bool is_signed, const char *contract) {
    const std::vector<uint8_t> original = data;
    RepresentationValue value = sentinel_value();
    const DecodeStatus status =
        decode_representation(representation, data.data(), data.size(), 0, value);
    check(status == DecodeStatus::OK && value.representation == representation &&
              value.numeric.raw == raw && value.numeric.is_signed == is_signed &&
              value.encoded == data.data() && value.encoded_length == data.size() &&
              value.text_length == 0 && data == original,
          contract);
}

void expect_signed(Representation representation, const std::vector<uint8_t> &data, int64_t expected,
                   const char *contract) {
    const std::vector<uint8_t> original = data;
    RepresentationValue value = sentinel_value();
    const DecodeStatus status =
        decode_representation(representation, data.data(), data.size(), 0, value);
    check(status == DecodeStatus::OK && value.numeric.signed_value() == expected &&
              value.representation == representation && value.encoded == data.data() &&
              value.encoded_length == data.size() && data == original,
          contract);
}

void expect_reject(Representation representation, const std::vector<uint8_t> &data,
                   DecodeStatus expected, const char *contract) {
    const std::vector<uint8_t> original = data;
    RepresentationValue value = sentinel_value();
    const DecodeStatus status =
        decode_representation(representation, data.data(), data.size(), 0, value);
    check(status == expected && same_sentinel(value) && data == original, contract);
}

void expect_text(const std::vector<uint8_t> &data, std::size_t capacity, DecodeStatus expected,
                 std::size_t text_length, std::size_t encoded_length, const char *contract) {
    const std::vector<uint8_t> original = data;
    RepresentationValue value = sentinel_value();
    const DecodeStatus status =
        decode_representation(Representation::TEXT, data.data(), data.size(), capacity, value);
    if (expected != DecodeStatus::OK) {
        check(status == expected && same_sentinel(value) && data == original, contract);
        return;
    }
    check(status == DecodeStatus::OK && value.representation == Representation::TEXT &&
              value.numeric.raw == 0 && !value.numeric.is_signed && value.encoded == data.data() &&
              value.encoded_length == encoded_length && value.text_length == text_length &&
              data == original,
          contract);
}

void expect_fit(Representation representation, uint64_t raw, bool is_signed, bool expected,
                const char *contract) {
    WireValue value;
    value.raw = raw;
    value.is_signed = is_signed;
    check(representation_value_fits(representation, value) == expected, contract);
}

}  // namespace

int main() {
    // Selector metadata is independent of payload length and never inferred.
    check(representation_known(Representation::BOOL) && representation_known(Representation::UINT8) &&
              representation_known(Representation::INT8),
          "BOOL/UINT8/INT8 are known selectors");
    check(representation_known(Representation::UINT16) && representation_known(Representation::INT16),
          "UINT16/INT16 are known selectors");
    check(representation_known(Representation::UINT32) && representation_known(Representation::INT32),
          "UINT32/INT32 are known selectors");
    check(representation_known(Representation::UINT64) && representation_known(Representation::INT64),
          "UINT64/INT64 are known selectors");
    check(representation_known(Representation::TEXT) && representation_known(Representation::TIME) &&
              representation_known(Representation::VERSION),
          "TEXT/TIME/VERSION are known selectors");
    check(!representation_known(static_cast<Representation>(0x0C)) &&
              !representation_known(static_cast<Representation>(0xFF)),
          "selectors above 0x0B are unknown");

    check(representation_supported(Representation::BOOL) &&
              representation_supported(Representation::UINT8) &&
              representation_supported(Representation::UINT16) &&
              representation_supported(Representation::UINT32) &&
              representation_supported(Representation::UINT64) &&
              representation_supported(Representation::INT8) &&
              representation_supported(Representation::INT16) &&
              representation_supported(Representation::INT64) &&
              representation_supported(Representation::TEXT) &&
              representation_supported(Representation::VERSION),
          "adopted selectors are supported");
    check(!representation_supported(Representation::INT32) &&
              !representation_supported(Representation::TIME),
          "unused INT32/TIME selectors are declared but not adopted");

    check(representation_width(Representation::BOOL) == 1 &&
              representation_width(Representation::UINT8) == 1 &&
              representation_width(Representation::INT8) == 1,
          "BOOL/UINT8/INT8 declare one byte");
    check(representation_width(Representation::UINT16) == 2 &&
              representation_width(Representation::INT16) == 2,
          "UINT16/INT16 declare two bytes");
    check(representation_width(Representation::UINT32) == 4 &&
              representation_width(Representation::INT32) == 4 &&
              representation_width(Representation::TIME) == 4 &&
              representation_width(Representation::VERSION) == 4,
          "32-bit selectors declare four bytes");
    check(representation_width(Representation::UINT64) == 8 &&
              representation_width(Representation::INT64) == 8,
          "UINT64 and INT64 declare eight bytes");
    check(representation_width(Representation::TEXT) == 0 &&
              representation_width(Representation::UNKNOWN) == 0,
          "TEXT and UNKNOWN declare no fixed width");
    check(representation_is_text(Representation::TEXT) && !representation_is_text(Representation::VERSION),
          "TEXT is the only text selector");
    check(representation_is_signed(Representation::INT8) && representation_is_signed(Representation::INT16) &&
              representation_is_signed(Representation::INT32) &&
              representation_is_signed(Representation::INT64) &&
              !representation_is_signed(Representation::BOOL) &&
              !representation_is_signed(Representation::UINT64) &&
              !representation_is_signed(Representation::VERSION),
          "signedness follows the declared selector");
    check(representation_is_fixed_width(Representation::UINT16) &&
              !representation_is_fixed_width(Representation::TEXT) &&
              !representation_is_fixed_width(Representation::UNKNOWN),
          "fixed-width predicate excludes TEXT/UNKNOWN");

    // BOOL uses one wire byte: 00 is false; every nonzero octet normalizes to canonical true.
    expect_value(Representation::BOOL, {0}, 0, false, "BOOL wire 00 is canonical false");
    expect_value(Representation::BOOL, {1}, 1, false, "BOOL wire 01 is canonical true");
    expect_value(Representation::BOOL, {2}, 1, false, "BOOL wire 02 normalizes to canonical true");
    expect_value(Representation::BOOL, {0xff}, 1, false, "BOOL wire ff normalizes to canonical true");
    for (unsigned byte = 0; byte < 256; ++byte) {
        const uint8_t octet = static_cast<uint8_t>(byte);
        const std::vector<uint8_t> data{octet};
        RepresentationValue value = sentinel_value();
        const uint64_t expected = octet == 0 ? 0 : 1;
        const DecodeStatus status =
            decode_representation(Representation::BOOL, data.data(), data.size(), 0, value);
        if (status != DecodeStatus::OK || value.numeric.raw != expected || value.numeric.is_signed ||
            value.encoded != data.data() || value.encoded_length != 1 || value.text_length != 0 ||
            data.size() != 1 || data[0] != octet) {
            std::fprintf(
                stderr,
                "FAIL: BOOL wire byte 0x%02x expected accepted raw=%llu unsigned with unchanged input\n",
                octet, static_cast<unsigned long long>(expected));
            ++failures;
        }
    }
    // Named accepted current contract vectors (TRANSPORT.md selector 0; VECTORS.json).
    struct BoolVector {
        const char *id;
        uint8_t wire;
        uint64_t raw;
    };
    const BoolVector current_vectors[] = {
        {"ACC-D20-P08-R1-T-1297-B", 0xff, 1}, {"ACC-D20-P08-R1-T-1298-B", 0xff, 1},
        {"ACC-D20-P08-R1-T-1299-B", 0xff, 1}, {"ACC-D20-P08-R1-T-1300-B", 0xff, 1},
        {"ACC-D20-P08-R1-T-1301-B", 0xff, 1}, {"ACC-D20-P08-R1-T-1302-B", 0xff, 1},
        {"ACC-D20-P08-R1-T-1303-B", 0xff, 1}, {"ACC-D20-P08-R1-T-1304-B", 0xff, 1},
        {"ACC-D20-P01-R2-T-17-SENTINEL", 0xff, 1}, {"ACC-D20-P04-R1-T-210-SENTINEL", 0xff, 1},
        {"ACC-D20-P04-R1-T-211-SENTINEL", 0xff, 1}, {"ACC-D20-P09-R1-T-222-B", 0xff, 1},
        {"ACC-D20-P03-R1-T-229-NONZERO", 0x02, 1}, {"ACC-D20-P04-R1-T-386-SENTINEL", 0xff, 1},
        {"ACC-D20-P06-R1-T-402-MAX", 0xff, 1}, {"ACC-D20-P06-R1-T-402-SENTINEL", 0xff, 1},
        {"ACC-D20-P05-R1-T-419-NONZERO", 0x02, 1},
    };
    for (const auto &entry : current_vectors) {
        const std::vector<uint8_t> data{entry.wire};
        RepresentationValue value = sentinel_value();
        check(decode_representation(Representation::BOOL, data.data(), data.size(), 0, value) ==
                  DecodeStatus::OK &&
                  value.numeric.raw == entry.raw && !value.numeric.is_signed &&
                  value.encoded == data.data() && value.encoded_length == 1 &&
                  data.size() == 1 && data[0] == entry.wire,
              entry.id);
    }

    // Unsigned widths preserve exact little-endian bits above the signed range.
    expect_value(Representation::UINT8, {0}, 0, false, "UINT8 zero");
    expect_value(Representation::UINT8, {0x7f}, 127, false, "UINT8 127");
    expect_value(Representation::UINT8, {0x80}, 128, false, "UINT8 128 stays unsigned");
    expect_value(Representation::UINT8, {0xff}, 255, false, "UINT8 maximum");
    expect_value(Representation::UINT16, {0x34, 0x12}, 0x1234, false, "UINT16 little-endian order");
    expect_value(Representation::UINT16, {0xff, 0xff}, 65535, false, "UINT16 maximum");
    expect_value(Representation::UINT32, {0x78, 0x56, 0x34, 0x12}, 0x12345678ULL, false,
                 "UINT32 little-endian order");
    expect_value(Representation::UINT32, {0, 0, 0, 0x80}, 2147483648ULL, false,
                 "UINT32 high bit stays unsigned");
    expect_value(Representation::UINT32, {0xff, 0xff, 0xff, 0xff}, 4294967295ULL, false,
                 "UINT32 maximum");

    // UINT64 keeps all 64 unsigned bits, including bit 63, in little-endian order.
    expect_value(Representation::UINT64, {0, 0, 0, 0, 0, 0, 0, 0}, 0, false, "UINT64 zero");
    expect_value(Representation::UINT64, {0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef},
                 0xefcdab8967452301ULL, false, "UINT64 little-endian byte order");
    expect_value(Representation::UINT64, {0x2c, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80},
                 0x800000000000012cULL, false,
                 "UINT64 selector-4 high-bit boundary stays unsigned");
    expect_value(Representation::UINT64, {0, 0, 0, 0, 0, 0, 0, 0x80}, 0x8000000000000000ULL, false,
                 "UINT64 bit 63 is preserved without sign extension");
    expect_value(Representation::UINT64, {0xfe, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff},
                 0xfffffffffffffffeULL, false, "UINT64 high boundary adjacent to maximum");
    expect_value(Representation::UINT64, {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}, UINT64_MAX,
                 false, "UINT64 maximum stays exact and unsigned");
    expect_reject(Representation::UINT64, {0x2c, 0x01, 0, 0, 0, 0, 0}, DecodeStatus::WIDTH_MISMATCH,
                  "UINT64 rejects a seven-byte payload without changing output");
    expect_reject(Representation::UINT64, {0x2c, 0x01, 0, 0, 0, 0, 0, 0x80, 0x00},
                  DecodeStatus::WIDTH_MISMATCH,
                  "UINT64 rejects a nine-byte payload without changing output");

    // Signed widths sign-extend to the full width without losing the raw bits.
    expect_signed(Representation::INT8, {0}, 0, "INT8 zero");
    expect_signed(Representation::INT8, {0x7f}, 127, "INT8 maximum");
    expect_signed(Representation::INT8, {0x80}, -128, "INT8 minimum");
    expect_signed(Representation::INT8, {0xff}, -1, "INT8 negative one");
    expect_value(Representation::INT8, {0xff}, UINT64_MAX, true,
                 "INT8 negative one sign-extends to full width");
    expect_signed(Representation::INT16, {0xff, 0x7f}, 32767, "INT16 maximum");
    expect_signed(Representation::INT16, {0, 0x80}, -32768, "INT16 minimum");
    expect_signed(Representation::INT16, {0x85, 0xff}, -123, "INT16 negative value");
    expect_value(Representation::INT16, {0x85, 0xff}, 0xffffffffffffff85ULL, true,
                 "INT16 negative value sign-extends to full width");
    expect_signed(Representation::INT64, {0, 0, 0, 0, 0, 0, 0, 0}, 0, "INT64 zero");
    expect_signed(Representation::INT64, {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f}, INT64_MAX,
                  "INT64 maximum");
    expect_signed(Representation::INT64, {0, 0, 0, 0, 0, 0, 0, 0x80}, INT64_MIN,
                  "INT64 minimum without signed overflow");
    expect_signed(Representation::INT64, {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}, -1,
                  "INT64 negative one");
    expect_value(Representation::INT64, {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}, UINT64_MAX,
                 true, "INT64 negative one retains all 64 bits");
    expect_value(Representation::INT64, {0x2c, 0x01, 0, 0, 0, 0, 0, 0x80}, 0x800000000000012cULL, true,
                 "INT64 high-bit payload keeps exact bits");

    // VERSION is a raw four-byte unsigned value; no semantic display is invented.
    expect_value(Representation::VERSION, {0x78, 0x56, 0x34, 0x12}, 0x12345678ULL, false,
                 "VERSION raw little-endian unsigned value");
    expect_value(Representation::VERSION, {0, 0, 0, 0x80}, 0x80000000ULL, false,
                 "VERSION high bit stays unsigned");
    expect_reject(Representation::VERSION, {1, 2, 3}, DecodeStatus::WIDTH_MISMATCH,
                  "VERSION rejects a short payload atomically");
    expect_reject(Representation::VERSION, {1, 2, 3, 4, 5}, DecodeStatus::WIDTH_MISMATCH,
                  "VERSION rejects a long payload atomically");

    // TEXT uses an explicit caller capacity; consumed bytes include one NUL.
    expect_text({0}, 1, DecodeStatus::OK, 0, 1, "empty TEXT fits a NUL-inclusive capacity of one");
    expect_text({'a', 'b', 'c', 0}, 4, DecodeStatus::OK, 3, 4,
                "TEXT capacity four accepts three characters plus NUL");
    expect_text({'a', 'b', 0}, 3, DecodeStatus::OK, 2, 3,
                "TEXT capacity boundary equals terminator index plus one");
    expect_text({'h', 'i', 0, 'x', 'y'}, 8, DecodeStatus::OK, 2, 3,
                "TEXT consumes through the first NUL and leaves trailing body bytes unconsumed");
    expect_text({'a', 'b', 0}, 2, DecodeStatus::TEXT_TOO_LONG, 0, 0,
                "TEXT terminator at the capacity index is over budget");
    expect_text({'a', 'b', 'c'}, 8, DecodeStatus::TEXT_UNTERMINATED, 0, 0,
                "unterminated TEXT is rejected atomically");
    expect_text({0}, 0, DecodeStatus::TEXT_UNSUPPORTED, 0, 0,
                "TEXT without an explicit capacity is unsupported");
    expect_text({}, 8, DecodeStatus::TEXT_UNTERMINATED, 0, 0,
                "empty TEXT payload has no terminator");
    {
        RepresentationValue value = sentinel_value();
        const DecodeStatus status =
            decode_representation(Representation::TEXT, nullptr, 5, 8, value);
        check(status == DecodeStatus::TEXT_UNTERMINATED && same_sentinel(value),
              "null TEXT input is rejected atomically");
    }

    // Every adopted fixed-width selector rejects every other width from 0 through 9.
    struct TypeWidth {
        Representation representation;
        size_t width;
    };
    const TypeWidth declared[] = {
        {Representation::BOOL, 1},  {Representation::UINT8, 1}, {Representation::UINT16, 2},
        {Representation::UINT32, 4}, {Representation::UINT64, 8}, {Representation::INT8, 1},
        {Representation::INT16, 2}, {Representation::INT64, 8}, {Representation::VERSION, 4},
    };
    for (const auto &entry : declared) {
        for (size_t width = 0; width <= 9; ++width) {
            if (width == entry.width)
                continue;
            expect_reject(entry.representation, std::vector<uint8_t>(width, 0xa5),
                          DecodeStatus::WIDTH_MISMATCH,
                          "declared type rejects every wrong width atomically with input unchanged");
        }
    }

    // INT32/TIME are established selectors but explicitly unsupported by this cut.
    for (size_t width = 0; width <= 9; ++width) {
        expect_reject(Representation::INT32, std::vector<uint8_t>(width, 0x5a),
                      DecodeStatus::UNSUPPORTED_REPRESENTATION,
                      "unadopted INT32 is rejected at every length without changing output");
        expect_reject(Representation::TIME, std::vector<uint8_t>(width, 0x5a),
                      DecodeStatus::UNSUPPORTED_REPRESENTATION,
                      "unadopted TIME is rejected at every length without changing output");
    }

    // Unknown selector codes are rejected at every length.
    for (size_t width = 0; width <= 9; ++width) {
        expect_reject(Representation::UNKNOWN, std::vector<uint8_t>(width, 0x5a),
                      DecodeStatus::UNKNOWN_REPRESENTATION,
                      "UNKNOWN selector is rejected without changing output or input");
        expect_reject(static_cast<Representation>(0x0C), std::vector<uint8_t>(width, 0x5a),
                      DecodeStatus::UNKNOWN_REPRESENTATION,
                      "selector 0x0C is unknown and rejected without changing output or input");
        expect_reject(static_cast<Representation>(0xFF), std::vector<uint8_t>(width, 0x5a),
                      DecodeStatus::UNKNOWN_REPRESENTATION,
                      "selector 0xFF is unknown and rejected without changing output or input");
    }

    // Canonical-value predicate validates exact widths/signedness without repair.
    expect_fit(Representation::BOOL, 0, false, true, "BOOL canonical zero fits");
    expect_fit(Representation::BOOL, 1, false, true, "BOOL canonical one fits");
    expect_fit(Representation::BOOL, 2, false, false, "BOOL raw two is not canonical");
    expect_fit(Representation::BOOL, 1, true, false, "BOOL must be unsigned");
    expect_fit(Representation::UINT8, 255, false, true, "UINT8 maximum fits");
    expect_fit(Representation::UINT8, 256, false, false, "UINT8 stray high bit is rejected");
    expect_fit(Representation::UINT8, 1, true, false, "UINT8 signedness mismatch is rejected");
    expect_fit(Representation::UINT16, 65535, false, true, "UINT16 maximum fits");
    expect_fit(Representation::UINT16, 65536, false, false, "UINT16 stray high bit is rejected");
    expect_fit(Representation::UINT32, 0xFFFFFFFFULL, false, true, "UINT32 maximum fits");
    expect_fit(Representation::UINT32, 0x100000000ULL, false, false, "UINT32 stray high bit is rejected");
    expect_fit(Representation::UINT64, UINT64_MAX, false, true, "UINT64 full range fits");
    expect_fit(Representation::UINT64, UINT64_MAX, true, false, "UINT64 signedness mismatch is rejected");
    expect_fit(Representation::INT8, 0x7f, true, true, "INT8 positive maximum fits");
    expect_fit(Representation::INT8, 0xffffffffffffff80ULL, true, true, "INT8 sign-extended minimum fits");
    expect_fit(Representation::INT8, 0x80, true, false, "INT8 minimum without sign extension is rejected");
    expect_fit(Representation::INT8, 0x80, false, false, "INT8 unsigned is rejected");
    expect_fit(Representation::INT16, 0xffffffffffff8000ULL, true, true,
              "INT16 sign-extended minimum fits");
    expect_fit(Representation::INT16, 0x8000, true, false,
              "INT16 minimum without sign extension is rejected");
    expect_fit(Representation::INT64, 0x8000000000000000ULL, true, true,
              "INT64 minimum full bits fit");
    expect_fit(Representation::INT64, 0, false, false, "INT64 unsigned is rejected");
    expect_fit(Representation::VERSION, 0xFFFFFFFFULL, false, true, "VERSION raw maximum fits");
    expect_fit(Representation::VERSION, 0x100000000ULL, false, false,
              "VERSION stray high bit is rejected");
    expect_fit(Representation::VERSION, 1, true, false, "VERSION must be unsigned");
    expect_fit(Representation::TEXT, 0, false, false, "TEXT has no fixed-width numeric canonical value");
    expect_fit(Representation::INT32, 1, true, false, "unadopted INT32 has no adopted canonical check");
    expect_fit(Representation::TIME, 1, false, false, "unadopted TIME has no adopted canonical check");
    expect_fit(Representation::UNKNOWN, 0, false, false, "UNKNOWN has no canonical check");

    // A successful decode replaces a previously rejected/unchanged output and
    // borrows the exact input bytes.
    {
        const std::vector<uint8_t> bytes{0x34, 0x12};
        RepresentationValue value = sentinel_value();
        check(decode_representation(Representation::UINT16, bytes.data(), bytes.size(), 0, value) ==
                      DecodeStatus::OK &&
                  value.numeric.raw == 0x1234 && !value.numeric.is_signed &&
                  value.encoded == bytes.data() && value.encoded_length == 2,
              "successful decode replaces prior output and borrows exact bytes");
    }

    if (failures != 0) {
        std::fprintf(stderr, "%d representation decoder check(s) failed\n", failures);
        return 1;
    }
    std::printf("PASS: pure representation wire decoder checks\n");
    return 0;
}
