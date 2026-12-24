#pragma once
#ifdef USE_SELECT
#include "esphome/components/select/select.h"
#include "esphome/core/preferences.h"
#include "zehnder_comfoair_command.h"
#include <functional>
namespace zehnder_comfoair_q {
enum class SelectCommandKind : uint8_t { PROPERTY, TIMER_LEVEL, TIMER_PROFILE, BALANCE };
class CommandSelect : public esphome::select::Select, public esphome::Component {
 public:
    void set_binding(SelectCommandKind kind) { kind_=kind; }
    void set_target_key(const char *key) { key_=key; }
    void set_parent(ZehnderComfoAirCommand *parent) {
        parent_=parent;
        const auto cb=[](void *context,uint32_t handle) {
            auto *self=static_cast<CommandSelect *>(context);
            if (self->kind_==SelectCommandKind::BALANCE) {
                ProgramSnapshot result;
                if (self->parent_->program_matches(self->key_,handle)) self->parent_->consume_program(handle,result);
            } else {
                CommandSnapshot result;
                if (self->parent_->copy_outcome(handle,result) && self->parent_->matches_target(self->key_,result.target)) self->parent_->consume_outcome(handle,result);
            }
        };
        if (!parent_ || !(kind_==SelectCommandKind::BALANCE?parent_->add_program_callback(cb,this):parent_->add_outcome_callback(cb,this))) mark_failed();
    }
    void set_values(const std::vector<uint8_t> &values) { values_=values; }
    void set_restore_value(bool restore) { restore_=restore; }
    void set_initial_index(std::size_t value) { initial_=value; }
    void set_publish_on_accept(bool publish) { publish_=publish; }
    void set_guard(std::function<bool(uint8_t)> guard) { guard_=std::move(guard); }
    float get_setup_priority() const override { return esphome::setup_priority::HARDWARE; }
    void setup() override {
        std::size_t index=initial_;
        if (restore_) { preference_=make_entity_preference<std::size_t>(); if (!preference_.load(&index) || !has_index(index)) index=initial_; }
        if (has_index(index)) publish_state(index);
    }
    CommandSubmitResult request_value(uint8_t value,ExplicitCommandIntent intent) {
        std::size_t index=0;
        while (index<values_.size() && values_[index]!=value) ++index;
        if (!parent_ || index==values_.size()) return {CommandSubmitStatus::INVALID_ARGUMENT,0};
        if (guard_ && !guard_(value)) return {CommandSubmitStatus::NO_CHANGE,0};
        CommandSubmitResult result;
        switch (kind_) {
            case SelectCommandKind::PROPERTY: result=parent_->submit(key_,CommandValue::u8(value),intent); break;
            case SelectCommandKind::TIMER_LEVEL: result=parent_->submit_timer(key_,TimerArguments::enable(value),intent); break;
            case SelectCommandKind::TIMER_PROFILE: result=parent_->submit_timer(key_,TimerArguments::enable(value,0xffffffff),intent); break;
            case SelectCommandKind::BALANCE: result=parent_->submit_balance(key_,value,intent); break;
        }
        if (result.accepted() && publish_) { publish_state(index); if (restore_) preference_.save(&index); }
        return result;
    }
 protected:
    void control(std::size_t index) override { if (index<values_.size()) request_value(values_[index],ExplicitCommandIntent::user_action()); }
    ZehnderComfoAirCommand *parent_=nullptr;
    const char *key_=nullptr;
    SelectCommandKind kind_=SelectCommandKind::PROPERTY;
    std::vector<uint8_t> values_{};
    esphome::ESPPreferenceObject preference_{};
    std::function<bool(uint8_t)> guard_{};
    std::size_t initial_=0;
    bool restore_=false,publish_=true;
};
}
#endif
