#pragma once
#include "zehnder_comfoair_command.h"

namespace zehnder_comfoair_q {
// Only the existing fixed Auto procedure uses this scope. Standard ESPHome
// conditions/delays carry the original token by value inside the child action list.
class AutoProgramAction : public esphome::Action<>, public esphome::Component {
 public:
    AutoProgramAction(ZehnderComfoAirCommand *parent,const char *key) : parent_(parent),key_(key) {
        if (!parent_->add_program_callback([](void *context,uint32_t token) {
            auto *self=static_cast<AutoProgramAction *>(context); ProgramSnapshot result;
            if (self->parent_->program_matches(self->key_,token)) self->parent_->consume_program(token,result);
        },this)) mark_failed();
    }
    void add_actions(const std::initializer_list<esphome::Action<uint32_t> *> &actions) { actions_.add_actions(actions); }
    void play_complex() override {
        if (this->num_running_) return;
        const auto result=parent_->begin_auto(key_,ExplicitCommandIntent::user_action());
        if (!result.accepted()) return;
        token_=result.handle; this->num_running_++;
        actions_.play(token_);
        if (!actions_.is_running()) finish_();
    }
    void loop() override { if (this->num_running_ && !actions_.is_running()) finish_(); }
 protected:
    void play() override {}
    void stop() override {
        const uint32_t original=token_; token_=0;
        actions_.stop(); parent_->stop_program(original);
    }
    void finish_() {
        const uint32_t original=token_; token_=0;
        parent_->end_program(original); this->play_next_();
    }
    ZehnderComfoAirCommand *parent_;
    const char *key_;
    uint32_t token_=0;
    esphome::ActionList<uint32_t> actions_{};
};
}
