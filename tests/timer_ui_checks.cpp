using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
auto &bus=*id(test_bus);
const std::string test=std::getenv("T_CASE")?std::getenv("T_CASE"):"boot";
check(bus.sent.empty() && bus.requests.empty(),"actual all27-caller composition has no startup control/request write");
check(!id(comfoair_commands).is_failed() && !id(comfoair_rmi).is_failed(),"one selected execution owner ready");
if (test=="restore") {
    check(id(balance_mode_select).current_option()=="Exhaust Only","original persisted balance option index restored");
    check(id(temperature_passive_select).current_option()=="Auto only" && id(humidity_comfort_select).current_option()=="Auto only" &&
          id(humidity_protection_select).current_option()=="Auto only","all three original SET preference indices restored without new intent");
    t_test::finish(bus.sent.empty(),"restored publication is not command intent");
}
if (test=="boot") t_test::finish(true,"fresh requested displays/Auto-Away disabled/fan no-restore cause no control write");
bus.receive(81,std::vector<uint8_t>{42,0,0,0});
const auto *raw=id(comfoair).get_raw_state({81,true,0,0});
check(raw && raw->value.raw==42,"canonical PDO source available without derived readiness");
const auto raw_commit=raw?raw->commit_id:0;
id(fan_level).publish_state("Away");
id(temperature_profile).publish_state("Normal");
id(operating_mode).publish_state("Auto");
auto select_value=[](auto *select,const char *option) { auto call=select->make_call();call.set_option(option);call.perform(); };
if (test.rfind("button",0)==0) {
    const unsigned i=unsigned(std::atoi(test.c_str()+6));
    esphome::button::Button *buttons[]={id(test_button0),id(test_button1),id(test_button2),id(test_button3),id(test_button4),id(test_button5),id(test_button6),id(test_button7),id(test_button8)};
    buttons[i]->press();
} else if (test.rfind("balance",0)==0) {
    const unsigned i=unsigned(std::atoi(test.c_str()+7)); const char *names[]={"Balanced","Supply Only","Exhaust Only"};
    select_value(id(balance_mode_select),names[i]);
    check(bus.sent.size()==(i?3u:2u),"balance reserves/displays both immediate requests before any ACK");
    check(id(balance_mode_select).current_option()==names[i],"accepted balance requested state published before ACK");
    check(esphome::global_preferences->sync(),"actual balance preferences file synced"); const auto before=t_test::preferences();
    check(!before.empty(),"balance disk comparison uses actual persisted bytes");
    select_value(id(balance_mode_select),names[(i+1)%3]);
    esphome::global_preferences->sync();
    check(id(balance_mode_select).current_option()==names[i] && t_test::preferences()==before,"locally Busy balance changes neither display nor actual preferences file");
} else if (test=="fan_equal" || test=="fan_off" || test=="fan_speed") {
    id(fan_level_raw).publish_state(2);id(fan_level).publish_state("Medium");
    auto call=id(comfoair_fan).make_call();call.set_state(true);call.set_speed(2);call.perform();
    check(bus.sent.empty(),"fan feedback equality suppresses both Auto delegation and preset echo");
    if (test=="fan_off") { auto off=id(comfoair_fan).make_call();off.set_state(false);off.perform(); }
    else if (test=="fan_speed") { auto speed=id(comfoair_fan).make_call();speed.set_speed(3);speed.perform(); }
    else t_test::finish(true,"pure source/fan synchronization creates no command");
} else if (test=="fan_missing") {
    auto call=id(comfoair_fan).make_call();call.set_state(true);call.set_speed(2);call.perform();
} else if (test=="fan_select") select_value(id(fan_level_select),"High");
else if (test=="profile_select") select_value(id(temperature_profile_select),"Warm");
else if (test=="manual") id(auto_ventilation).turn_off();
else if (test=="away_on") id(away_mode).turn_on();
else if (test=="away_off") id(away_mode).turn_off();
else if (test=="auto" || test=="stop" || test=="auto_skip" || test=="auto_repeat") {
    if (test=="auto" || test=="stop") id(operating_mode).publish_state("Boost");
    id(auto_ventilation).turn_on();
} else if (test=="save_restore") {
    select_value(id(temperature_passive_select),"Auto only");
} else if (test.rfind("set",0)==0) {
    const unsigned i=unsigned(std::atoi(test.c_str()+3));
    if (i<3) {
        CommandSelect *selects[]={id(temperature_passive_select),id(humidity_comfort_select),id(humidity_protection_select)};
        select_value(selects[i],"Auto only");
        check(selects[i]->current_option()=="Auto only","accepted property requested display unchanged by timer migration");
        auto preference=selects[i]->make_entity_preference<std::size_t>();std::size_t index=9;
        check(preference.load(&index) && index==1,"property preference index semantics retained");
        check(esphome::global_preferences->sync(),"actual property preferences file synced");const auto before=t_test::preferences();
        check(!before.empty(),"property disk comparison uses actual persisted bytes");
        select_value(selects[i],"Off");esphome::global_preferences->sync();
        check(selects[i]->current_option()=="Auto only" && t_test::preferences()==before,"property local Busy cannot change display or disk");
    } else if (i==3) select_value(id(temperature_profile_mode_requested),"Fixed");
    else {auto call=id(filter_lifetime_requested).make_call();call.set_value(300);call.perform();}
} else if (test.rfind("climate",0)==0) {
    auto call=id(comfoair_climate).make_call();
    call.set_mode(test=="climate_cool"?esphome::climate::CLIMATE_MODE_COOL:esphome::climate::CLIMATE_MODE_HEAT);
    call.set_target_temperature_low(22);call.set_target_temperature_high(23);call.perform();
    id(extract_air_temp).publish_state(test=="climate_cool"?30:18);
}
t_test::begun=esphome::millis();
id(comfoair).set_interval("normal-feature-check",5,[test,raw_commit]() {
    auto &bus=*id(test_bus);t_test::pump(bus);
    const auto elapsed=uint32_t(esphome::millis()-t_test::begun);
    const auto &events=t_test::events;
    if (test=="auto") {
        if (events.size()==1) id(operating_mode).publish_state("Manual (limited)");
        if (events.size()>=2) id(operating_mode).publish_state("Boost (RF)");
    }
    if (test=="stop" && elapsed>100 && !t_test::stopped) {t_test::stopped=true;id(auto_ventilation).turn_off();}
    if (test=="auto_repeat" && t_test::result_seen && t_test::result_count==1 && elapsed>1250 && !t_test::second) {
        t_test::second=true;id(auto_ventilation).turn_on();
    }
    if (test=="climate_idle" && events.size()==1 && !t_test::second) {
        t_test::second=true;id(temperature_profile).publish_state("Warm");id(extract_air_temp).publish_state(22.5f);
    }
    if (test=="save_restore") {
        auto choose=[](auto *select,const char *value) {auto call=select->make_call();call.set_option(value);call.perform();};
        if (elapsed>1100 && t_test::saved_step==0) {++t_test::saved_step;choose(id(humidity_comfort_select),"Auto only");}
        if (elapsed>2200 && t_test::saved_step==1) {++t_test::saved_step;choose(id(humidity_protection_select),"Auto only");}
        if (elapsed>3300 && t_test::saved_step==2) {++t_test::saved_step;choose(id(balance_mode_select),"Exhaust Only");}
    }
    const bool is_auto=test=="auto" || test=="auto_skip" || test=="auto_repeat" || test=="fan_missing";
    const auto wait=test=="save_restore"?3700u:test=="auto"?4400u:test=="auto_repeat"?2600u:test=="stop"?1500u:test.rfind("climate",0)==0?2600u:is_auto?1400u:80u;
    if (elapsed<wait) return;
    using t_test::enable;using t_test::disable;
    std::vector<std::vector<uint8_t>> expected;
    if (test.rfind("button",0)==0) {
        const unsigned i=unsigned(std::atoi(test.c_str()+6));
        const std::vector<std::vector<uint8_t>> commands={enable(1,6,3,900),enable(1,6,3,3600),enable(1,6,3,10800),enable(1,6,3,43200),disable(1,6),enable(2,1,1,3600),enable(2,1,1,43200),disable(2,1),enable(2,1,2,3600)};
        expected={commands[i]};
    } else if (test.rfind("balance",0)==0) {
        const unsigned i=unsigned(std::atoi(test.c_str()+7));expected={i==1?enable(6,1,0,0xffffffff):disable(6,1),i==2?enable(7,1,0,0xffffffff):disable(7,1)};
        check(t_test::result_seen && t_test::result.count==2 && t_test::result.complete,"actual balance UI consumer observes complete two-child result");
    } else if (test=="fan_select" || test=="fan_speed") expected={enable(1,1,3)};
    else if (test=="fan_off") expected={enable(1,1,0)};
    else if (test=="profile_select") expected={enable(3,1,2,0xffffffff)};
    else if (test=="manual") expected={enable(8,1,1)};
    else if (test=="away_on") expected={enable(1,11,0,0xffffffff)};
    else if (test=="away_off") expected={disable(1,11)};
    else if (test=="auto") {
        expected={disable(1,6),enable(8,1,1),disable(8,1),disable(1,1),disable(1,6)};
        check(events.size()==5 && events[1].time-events[0].time>=990 && events[2].time-events[1].time>=990 && events[3].time-events[2].time<20 && events[4].time-events[3].time>=990,
              "Auto retains decisions after delays and immediate ordered manual-off/fan-cancel without ACK waits");
    } else if (test=="stop") {
        expected={disable(1,6),enable(8,1,1)};
        check(t_test::result_seen && t_test::result.failure==CommandSubmitStatus::STOPPED && t_test::result.partial &&
              t_test::result.children[1].state==ProgramChildState::NOT_ATTEMPTED,"standard automation stop closes original context and marks unsent stages without compensation");
    } else if (test=="auto_skip" || test=="auto_repeat") {
        expected={disable(8,1),disable(1,1)};if(test=="auto_repeat"){expected.push_back(disable(8,1));expected.push_back(disable(1,1));}
        check(t_test::result_seen && t_test::result.children[0].state==ProgramChildState::SKIPPED && t_test::result.children[1].state==ProgramChildState::SKIPPED &&
              t_test::result.children[4].state==ProgramChildState::SKIPPED,"normal condition skips remain distinct from NotAttempted failure");
        if(test=="auto_repeat") check(t_test::result_count==2,"actual Auto UI consumer releases all five reserved credits for ordinary repeat");
    } else if (test=="fan_missing") expected={disable(8,1),disable(1,1),enable(1,1,2)};
    else if (test=="save_restore") {
        expected={{3,29,1,4,1},{3,29,1,6,1},{3,29,1,7,1},disable(6,1),enable(7,1,0,0xffffffff)};
        check(esphome::global_preferences->sync(),"actual accepted S/balance UI option indices synced to owned preferences file");
    } else if (test.rfind("set",0)==0) {
        const unsigned i=unsigned(std::atoi(test.c_str()+3));
        const std::vector<std::vector<uint8_t>> commands={{3,29,1,4,1},{3,29,1,6,1},{3,29,1,7,1},{3,29,1,8,1},{3,28,1,3,44,1}};expected={commands[i]};
    } else if (test=="climate_heat") expected={enable(3,1,2,0xffffffff)};
    else if (test=="climate_cool") expected={enable(3,1,1,0xffffffff)};
    else if (test=="climate_idle") expected={enable(3,1,2,0xffffffff),enable(3,1,0,0xffffffff)};
    check(events.size()==expected.size(),"all actual UI operations have exact explicit command count, no implicit GET/retry/feedback write");
    for (std::size_t i=0;i<events.size() && i<expected.size();++i) check(events[i].bytes==expected[i],"actual caller preserves exact typed ACTION/SET bytes, WIRE fields and sentinel");
    if (t_test::result_seen) {
        ProgramSnapshot out;check(!id(comfoair_commands).copy_program(t_test::result.handle,out),"real configured program UI callback releases credits; harness never consumes program");
    }
    if (test.rfind("climate",0)==0) {
        CommandSnapshot snapshot;check(id(comfoair_commands).copy_requested("temperature_profile",snapshot) && snapshot.origin==CommandOrigin::APPLICATION_ACTION,"thermostat retains legitimate application intent");
    }
    const auto *raw=id(comfoair).get_raw_state({81,true,0,0});
    check(raw && raw->value.raw==42 && raw->commit_id==raw_commit,"timer/SET/program execution never overwrites exact PDO source");
    t_test::finish(bus.requests.empty(),"all owned ordinary feature work finished");
});
