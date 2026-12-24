// Configured selected-none reader: ordinary public API, no protocol traffic.
using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
#ifdef USE_ZEHNDER_COMFOAIR_RMI_OWNER
#error Selected-none reader must not enable a runtime owner
#endif
static_assert(ZEHNDER_RMI_SESSION_CAPACITY == 0 && ZEHNDER_RMI_DESTINATION_CAPACITY == 0);
static_assert(ZEHNDER_RMI_REQUEST_CAPACITY == 0 && ZEHNDER_RMI_REPLY_CAPACITY == 0);
static_assert(ZEHNDER_RMI_VALUE_CAPACITY == 0 && REPRESENTATION_MAX_TEXT == 0);
static_assert(ZEHNDER_READ_SELECTION_CAPACITY == 0 && ZEHNDER_READ_CACHE_CAPACITY == 0);
static_assert(ZEHNDER_READ_SAMPLE_CAPACITY == 0 && ZEHNDER_READ_DESCRIPTOR_CAPACITY == 0);
static_assert(ZEHNDER_READ_DESCRIPTOR_BYTES_CAPACITY == 0 && ZEHNDER_READ_CALLBACK_CAPACITY == 0);
check(!id(reader).is_failed(), "configured zero reader setup succeeds without parent");
id(reader).loop();
check(!id(reader).request(0) && !id(reader).cancel(0), "configured zero reader keeps usable request/cancel API");
ZehnderComfoAirRead::Sample source;
source.commit_id = 99;
ZehnderComfoAirRead::Descriptor descriptor;
descriptor.commit_id = 98;
RmiOutcome outcome;
outcome.transaction = 97;
check(!id(reader).copy_reported(0, source) && source.commit_id == 99, "missing ACTUAL stays absent, output not replaced with zero");
check(!id(reader).copy_descriptor(0, descriptor) && descriptor.commit_id == 98, "missing descriptor stays absent");
check(!id(reader).copy_for_serve(0, 1, source), "empty reader has no source to serve");
check(!id(reader).copy_outcome(0, outcome) && outcome.transaction == 97, "empty reader has no invented transaction outcome");
check(id(test_bus).sent.empty() && id(test_bus).requests.empty(), "empty reader API and setup produce no TX");
std::printf("EMPTY_LAYOUT reader_metadata_bytes=%zu source_slots=0 descriptor_slots=0 route_slots=0 text_bytes=0 callback_slots=0 owner_instances=0\n", sizeof(*id(reader)));
std::exit(esphome::test_canbus::failures ? 1 : 0);
