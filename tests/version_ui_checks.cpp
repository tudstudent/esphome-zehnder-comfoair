using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
auto &bus=*id(test_bus);
auto &reader=*id(reported_settings);
const std::string test=std::getenv("R_CASE");
check(bus.sent.empty() && bus.requests.empty(),"optional read packages do not poll/read/write at startup");
check(!reader.is_failed(),"one canonical reader configured for actual package composition");
const ReadSource sources[]={{1,1,1,6},{1,1,1,7},{1,1,1,9},{1,1,1,10},{1,2,1,5}};
const uint32_t values[]={0,0x102,0x01000001,0x89abcdef,0x1234abcd};
const char *texts[]={"00000000","00000102","01000001","89ABCDEF","1234ABCD"};
esphome::button::Button *buttons[]={id(read_version_01_01_06),id(read_version_01_01_07),id(read_version_01_01_09),id(read_version_01_01_0a),id(read_version_02_01_05)};
esphome::text_sensor::TextSensor *sensors[]={id(version_01_01_06_raw),id(version_01_01_07_raw),id(version_01_01_09_raw),id(version_01_01_0a_raw),id(version_02_01_05_raw)};
ZehnderComfoAirRead::Sample source;
for(unsigned i=0;i<5;++i) check(!sensors[i]->has_state() && !reader.copy_reported(sources[i],source),"missing VERSION is absent, never fake initial zero");
check(!reader.request({1,1,1,99},RmiGetType::ACTUAL) && bus.sent.empty(),"unselected identity request refuses without TX");
const bool combined=std::getenv("R_COMBINED")!=nullptr;
const bool commands=std::getenv("R_COMMANDS")!=nullptr;
if(test.rfind("version",0)==0 || test=="error" || test=="timeout" || test=="command") {
    const unsigned chosen=test.rfind("version",0)==0?unsigned(std::atoi(test.c_str()+7)):0;
    buttons[chosen]->press();
    check(bus.sent.size()==1 && bus.sent.back().can_data_length_code==5 && bus.sent.back().data[0]==1 &&
          bus.sent.back().data[1]==sources[chosen].unit && bus.sent.back().data[2]==1 && bus.sent.back().data[3]==0x10 &&
          bus.sent.back().data[4]==sources[chosen].property,"actual manual button resolves exact SINGLE ACTUAL identity regardless of include order");
    const auto reply=make_rmi_response_expectation(bus.sent.back().can_id);
    if(test=="timeout") {
        esphome::delay(1001);reader.loop();
    } else if(test=="error") {
        bus.receive_frame(reply|(1u<<15),{0x11});
    } else {
        const uint32_t before=esphome::millis(); const auto value=values[chosen];
        bus.receive_frame(reply,{uint8_t(value),uint8_t(value>>8),uint8_t(value>>16),uint8_t(value>>24)});
        const uint32_t after=esphome::millis();
        check(reader.copy_reported(sources[chosen],source) && source.present && source.source==sources[chosen] &&
              source.representation==Representation::VERSION && !source.value.is_signed && source.value.raw==value && source.length==4 &&
              source.commit_id!=0 && source.can_id==reply && uint32_t(source.received_ms-before)<=uint32_t(after-before),"one codec -> exact identity/type/value/receipt/commit raw copy");
        for(unsigned i=0;i<4;++i) check(source.encoded[i]==uint8_t(value>>(8*i)),"raw original wire bytes remain exact independently of decoded-value hex");
        check(sensors[chosen]->has_state() && sensors[chosen]->state==texts[chosen],"real optional text publisher renders exact uppercase decoded uint32 without float or wire-order confusion");
        for(unsigned i=0;i<5;++i) if(i!=chosen) check(!sensors[i]->has_state(),"other VERSION identities cannot cross-publish");
        struct Publisher { unsigned calls=0;void publish_state(const std::string &) {++calls;} } publisher;
        const uint16_t index=std::getenv("R_VERSIONS_FIRST")?uint16_t(chosen):uint16_t(combined?5+chosen:chosen);
        check(!serve_reported_version(&reader,index,source.commit_id+1,sources[chosen],&publisher) &&
              !serve_reported_version(&reader,index,source.commit_id,{1,1,1,99},&publisher) && publisher.calls==0,
              "stored serving rejects stale commit or other source before publisher");
    }
    if(test=="error" || test=="timeout") {
        RmiOutcome outcome;
        check(reader.copy_outcome(sources[chosen],RmiGetType::ACTUAL,outcome) &&
              outcome.status==(test=="error"?RmiOutcomeStatus::ERROR:RmiOutcomeStatus::TIMEOUT) &&
              !reader.copy_reported(sources[chosen],source) && !sensors[chosen]->has_state(),"ordinary failed/no-reply outcome retains absence without fabricated display/sample");
    }
    if(combined) {
        check(!id(filter_lifetime_reported).has_state() && !id(temperature_passive_reported).has_state() && !id(temperature_profile_mode_reported).has_state(),
              "VERSION callbacks never publish into existing numeric settings even when indices move");
    }
    if(commands && test=="command") {
        const auto commit=source.commit_id;const auto receipt=source.received_ms;
        const auto result=id(balance_mode_select).request_value(1,ExplicitCommandIntent::user_action());
        check(result.accepted() && bus.sent.size()==4,"existing balance pair reserves/dispatches two actual children without ACK wait beside selected reader");
        bus.receive_frame(make_rmi_response_expectation(bus.sent[2].can_id),{});
        bus.receive_frame(make_rmi_response_expectation(bus.sent[3].can_id),{});
        ProgramSnapshot program;
        check(!id(comfoair_commands).copy_program(result.handle,program),"existing real UI callback releases program credits, no harness draining");
        check(reader.copy_reported(sources[0],source) && source.commit_id==commit && source.received_ms==receipt && source.value.raw==0 &&
              sensors[0]->state=="00000000","command ACK cannot alter VERSION source or serving authority");
    }
} else if(test.rfind("settings",0)==0) {
    const unsigned chosen=unsigned(std::atoi(test.c_str()+8));
    esphome::button::Button *settings[]={id(settings_button0),id(settings_button1),id(settings_button2),id(settings_button3),id(settings_button4)};
    const ReadSource identities[]={{1,28,1,3},{1,29,1,4},{1,29,1,8},{1,28,1,3},{1,28,1,3}};
    const RmiGetType parts[]={RmiGetType::ACTUAL,RmiGetType::ACTUAL,RmiGetType::ACTUAL,RmiGetType::RANGE,RmiGetType::STEP};
    settings[chosen]->press();
    check(bus.sent.size()==1 && bus.sent.back().data[1]==identities[chosen].unit && bus.sent.back().data[2]==1 &&
          bus.sent.back().data[3]==uint8_t(parts[chosen]) && bus.sent.back().data[4]==identities[chosen].property,
          "existing settings manual action resolves source+read part rather than positional group");
    if(chosen==0) bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id),{150,0});
    else if(chosen<3) bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id),{1});
    else bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id),{150,0,0,0,244,1,1,0});
    for(auto *sensor:sensors) check(!sensor->has_state(),"numeric/descriptor callbacks cannot publish VERSION readouts");
    if(chosen<3) {
        esphome::sensor::Sensor *numeric[]={id(filter_lifetime_reported),id(temperature_passive_reported),id(temperature_profile_mode_reported)};
        check(numeric[chosen]->has_state() && numeric[chosen]->state==(chosen==0?150:1) && reader.copy_reported(identities[chosen],source),
              "existing numeric serving and identity ACTUAL raw copies remain correct");
    } else {
        ZehnderComfoAirRead::Descriptor descriptor;
        check(reader.copy_descriptor(identities[chosen],parts[chosen],descriptor) && descriptor.read_part==parts[chosen] && descriptor.maximum.raw==500 && descriptor.step.raw==1 &&
              !reader.copy_reported(identities[chosen],source),"identity RANGE/STEP copies stay separate, never fabricated ACTUAL");
        const auto before=bus.sent.size();
        if(chosen==3) id(settings_button5).press();else id(settings_button6).press();
        check(bus.sent.size()==before,"stored descriptor display action uses exact identity and creates no TX");
    }
}
check(bus.requests.empty(),"no source/publication feedback or implicit PDO request");
std::exit(esphome::test_canbus::failures?1:0);
