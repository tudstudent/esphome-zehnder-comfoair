#include "components/zehnder_comfoair_command/command_value.h"
#include <cassert>
#include <cstddef>
#include <cstdio>

int main() {
    using namespace zehnder_comfoair_q;
    // Internal typed outcomes only: no frame construction, engine feed or transport.
    RmiOutcome remote;
    remote.transaction = 17;
    remote.kind = RmiRequestKind::SET;
    remote.status = RmiOutcomeStatus::ERROR;
    remote.origin = RmiOutcomeOrigin::REMOTE;
    remote.error = RmiError::MALFORMED;
    remote.error_code = 0x29;
    remote.received_ms = 31;
    RmiOutcome local = remote;
    local.origin = RmiOutcomeOrigin::LOCAL;
    assert(local.error == remote.error && local.error_code == remote.error_code);
    assert(command_phase_for_outcome(remote) == CommandPhase::SERVER_ERROR);
    assert(command_phase_for_outcome(local) == CommandPhase::PROTOCOL_ERROR);
    for (const auto &outcome : {remote, local}) {
        CommandSnapshot snapshot;
        snapshot.outcome = outcome;
        snapshot.phase = command_phase_for_outcome(outcome);
        snapshot.attempted = true;
        snapshot.present = true;
        const auto copied = snapshot;
        assert(copied.outcome.origin == outcome.origin && copied.outcome.error_code == 0x29);
        assert(copied.outcome.error == RmiError::MALFORMED && copied.outcome.transaction == 17 && copied.outcome.received_ms == 31);
        assert(copied.phase == (outcome.origin == RmiOutcomeOrigin::REMOTE ? CommandPhase::SERVER_ERROR : CommandPhase::PROTOCOL_ERROR));
        assert(copied.present && copied.attempted && !copied.pending);
    }
    RmiOutcome unknown = remote;
    unknown.error_code = 0xe7;
    unknown.error = rmi_error_from_byte(unknown.error_code);
    assert(unknown.error == RmiError::UNKNOWN_CODE);
    assert(command_phase_for_outcome(unknown) == CommandPhase::SERVER_ERROR && unknown.error_code == 0xe7);
    for (auto status : {RmiOutcomeStatus::OK, RmiOutcomeStatus::TIMEOUT, RmiOutcomeStatus::CANCELLED, RmiOutcomeStatus::TRANSPORT_ERROR}) {
        RmiOutcome outcome;
        outcome.status = status;
        outcome.origin = status == RmiOutcomeStatus::OK ? RmiOutcomeOrigin::REMOTE : RmiOutcomeOrigin::LOCAL;
        const auto expected = status == RmiOutcomeStatus::OK ? CommandPhase::ACKNOWLEDGED :
            status == RmiOutcomeStatus::TIMEOUT ? CommandPhase::TIMEOUT :
            status == RmiOutcomeStatus::CANCELLED ? CommandPhase::CANCELLED : CommandPhase::TRANSPORT_ERROR;
        assert(command_phase_for_outcome(outcome) == expected);
    }
    std::puts("PASS: same code0x29/two explicit origins, copied metadata, unknown raw remote code, unchanged non-error phases");
    std::printf("NATIVE_LAYOUT outcome=%zu origin_offset=%zu code_offset=%zu error_offset=%zu snapshot=%zu (not target ABI proof)\n",
        sizeof(RmiOutcome), offsetof(RmiOutcome, origin), offsetof(RmiOutcome, error_code), offsetof(RmiOutcome, error), sizeof(CommandSnapshot));
}
