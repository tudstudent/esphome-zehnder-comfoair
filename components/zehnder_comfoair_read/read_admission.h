#pragma once

// Public C++ runtime admission checks for selected RMI reads.
//
// The generated read_admission_table.h is a projection of the accepted shared
// P2 protocol_declarations.json facts and P5 operation admission classification;
// read_codegen.render_runtime_admission_table() renders it and tests require
// byte equality. This header owns only the executor-side checks that turn those
// projected facts into fail-closed admission for direct callers constructing
// ReadSelection/ReadGroup or calling the public engine start methods. It never
// grants traffic from a caller-supplied flag and performs no session/sequence
// allocation or transmission itself.

#include <cstddef>
#include <cstdint>

#include "../zehnder_comfoair_q/rmi_codec.h"
#include "read_admission_table.h"

namespace zehnder_comfoair_q {

inline const ReadAdmissionRow *find_read_admission_row(uint8_t unit, uint8_t subunit, uint8_t property) {
    for (std::size_t i = 0; i < READ_ADMISSION_ROW_COUNT; ++i) {
        const ReadAdmissionRow &row = READ_ADMISSION_ROWS[i];
        if (row.unit == unit && row.property == property && subunit >= row.first_subunit &&
            subunit <= row.last_subunit)
            return &row;
    }
    return nullptr;
}

inline bool read_operation_admitted(uint8_t unit, uint8_t subunit, uint8_t property,
                                    Representation representation, uint8_t read_part,
                                    std::size_t text_capacity) {
    const ReadAdmissionRow *row = find_read_admission_row(unit, subunit, property);
    if (row == nullptr) return false;
    if (static_cast<uint8_t>(representation) != row->selector) return false;
    if (representation_width(representation) != row->width) return false;
    if (read_part == static_cast<uint8_t>(RmiGetType::ACTUAL)) {
        if (row->actual_admitted == 0) return false;
    } else if (read_part == static_cast<uint8_t>(RmiGetType::RANGE)) {
        if (row->range_admitted == 0) return false;
    } else if (read_part == static_cast<uint8_t>(RmiGetType::STEP)) {
        if (row->step_admitted == 0) return false;
    } else {
        return false;
    }
    if (row->selector == static_cast<uint8_t>(Representation::TEXT)) {
        if (read_part != static_cast<uint8_t>(RmiGetType::ACTUAL)) return false;
        if (text_capacity == 0 || text_capacity > 64) return false;
        if (row->text_bound != 0 && text_capacity > row->text_bound) return false;
    } else if (text_capacity != 0) {
        return false;
    }
    return true;
}

inline bool read_scoped_multi_get_identity(uint8_t unit, uint8_t subunit, uint8_t property) {
    const bool node = unit == 1 && subunit == 1 && property == 20;
    const bool hmi = unit == 26 && subunit == 1 && property == 4;
    return node || hmi;
}

inline bool read_multi_get_member_admitted(uint8_t unit, uint8_t subunit, uint8_t property,
                                           Representation representation, uint8_t type_flags,
                                           std::size_t text_capacity) {
    if (type_flags != static_cast<uint8_t>(RmiGetType::ACTUAL)) return false;
    if (!read_scoped_multi_get_identity(unit, subunit, property)) return false;
    const ReadAdmissionRow *row = find_read_admission_row(unit, subunit, property);
    if (row == nullptr || row->selector != static_cast<uint8_t>(Representation::TEXT) || row->multi_get == 0)
        return false;
    return read_operation_admitted(unit, subunit, property, representation, type_flags, text_capacity);
}

inline bool read_multi_get_scope_admitted(const uint8_t *units, const uint8_t *subunits,
                                          const uint8_t *properties, std::size_t count) {
    if (units == nullptr || subunits == nullptr || properties == nullptr || count == 0 || count > 2) return false;
    bool has_node = false;
    bool has_hmi = false;
    for (std::size_t i = 0; i < count; ++i) {
        if (units[i] == 1 && subunits[i] == 1 && properties[i] == 20) {
            if (has_node) return false;
            has_node = true;
        } else if (units[i] == 26 && subunits[i] == 1 && properties[i] == 4) {
            if (has_hmi) return false;
            has_hmi = true;
        } else {
            return false;
        }
    }
    return has_node ? (count == 2 && has_hmi) : (count == 1 && has_hmi);
}

inline bool read_multi_get_binding_admitted(const RmiMultiGetBinding &binding) {
    if (binding.items == nullptr || binding.count == 0 || binding.count > 2) return false;
    uint8_t units[2] = {};
    uint8_t subunits[2] = {};
    uint8_t properties[2] = {};
    for (std::size_t i = 0; i < binding.count; ++i) {
        const RmiMultiGetBindingItem &item = binding.items[i];
        if (!read_multi_get_member_admitted(item.unit, item.subunit, item.property, item.representation,
                                            item.type_flags, item.text_capacity))
            return false;
        units[i] = item.unit;
        subunits[i] = item.subunit;
        properties[i] = item.property;
    }
    return read_multi_get_scope_admitted(units, subunits, properties, binding.count);
}

}  // namespace zehnder_comfoair_q
