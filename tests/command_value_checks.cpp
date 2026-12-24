#include "components/zehnder_comfoair_command/command_value.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace zehnder_comfoair_q;
    for (uint8_t property : {4, 6, 7, 8}) {
        CommandSelection selection{"setting", CommandTarget::property({1,29,1,property}), Representation::UINT8, 0, property == 8 ? 1 : 2};
        for (uint8_t value = 0; value <= selection.maximum; ++value) {
            const auto command = CommandValue::u8(value);
            assert(command_value_valid(selection, command));
            RepresentationValue wire; wire.representation = command.representation; wire.numeric = command.numeric;
            uint8_t bytes[6]{}; std::size_t written = 0;
            assert(encode_rmi_set({29,1,property,Representation::UINT8}, wire, bytes, sizeof(bytes), written) == RmiCodecStatus::OK);
            assert(written == 5 && bytes[0] == 3 && bytes[1] == 29 && bytes[2] == 1 && bytes[3] == property && bytes[4] == value);
        }
    }
    CommandSelection filter{"filter", CommandTarget::property({1,28,1,3}), Representation::UINT16, 0, 65535, CommandPermission::FILTER_REQUEST_ONLY};
    for (uint16_t value : {0, 150, 300, 65535}) {
        const auto command = CommandValue::u16(value);
        assert(command_value_valid(filter, command));
        RepresentationValue wire; wire.representation = command.representation; wire.numeric = command.numeric;
        uint8_t bytes[6]{}; std::size_t written = 0;
        assert(encode_rmi_set({28,1,3,Representation::UINT16}, wire, bytes, sizeof(bytes), written) == RmiCodecStatus::OK);
        assert(written == 6 && bytes[4] == (value & 255) && bytes[5] == (value >> 8));
    }
    std::printf("PASS: all current enum values and exact UINT16 local bounds use declared numeric SET representation\n");
    std::printf("NATIVE_ENGINE_BYTES command1_read0=%zu common2_read1=%zu read1=%zu\n",
        sizeof(RmiEngine<1,1,0,0>), sizeof(RmiEngine<2,1,8,1>), sizeof(RmiEngine<1,1,8,1>));
}
