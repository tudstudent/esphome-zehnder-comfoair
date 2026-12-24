#pragma once
#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/automation.h"
#include "esphome/components/zehnder_comfoair_rmi/zehnder_comfoair_rmi.h"
#include "command_value.h"
#include <cstring>
#include <vector>
#ifndef ZEHNDER_COMMAND_SELECTION_CAPACITY
#define ZEHNDER_COMMAND_SELECTION_CAPACITY 0
#define ZEHNDER_COMMAND_OUTCOME_CAPACITY 0
#define ZEHNDER_COMMAND_CALLBACK_CAPACITY 0
#endif
#ifndef ZEHNDER_COMMAND_PROGRAM_CAPACITY
#define ZEHNDER_COMMAND_PROGRAM_CAPACITY 0
#define ZEHNDER_COMMAND_PROGRAM_CHILD_CAPACITY 0
#define ZEHNDER_COMMAND_PROGRAM_CALLBACK_CAPACITY 0
#endif
namespace zehnder_comfoair_q {
class ZehnderComfoAirCommand : public esphome::Component, public RmiConsumer {
 public:
    using Callback = void (*)(void *, uint32_t);
    void set_parent(ZehnderComfoAirRmi *parent) { parent_ = parent; }
    bool configure(const std::vector<CommandSelection> &selection) {
        if (configured_ || selection.size()!=selections_.size()) return false;
        for (std::size_t i=0;i<selection.size();++i) {
            const auto &s=selection[i];
            if (!s.key || s.minimum>s.maximum) return false;
            if (s.target.kind==CommandTargetKind::PROPERTY) {
                if (!representation_is_fixed_width(s.representation) ||
                    (s.permission!=CommandPermission::CONTROL && s.permission!=CommandPermission::FILTER_REQUEST_ONLY)) return false;
            } else if (s.target.kind==CommandTargetKind::CONTROLLER_ACTION) {
                if (s.permission!=CommandPermission::EXPLICIT_CONTROLLER_MUTATION || s.representation!=Representation::UNKNOWN ||
                    s.minimum!=0 || s.maximum!=0 || s.ui_consumer || s.target.peer<1 || s.target.peer>63 ||
                    s.target.subunit!=1 || !controller_action_valid(controller_action_identity(s.target.unit,s.target.entry))) return false;
            } else if (s.target.kind!=CommandTargetKind::TIMER || s.target.unit!=21 || s.permission!=CommandPermission::TIMER_SERVER_CHECK ||
                       !timer_target_valid({s.target.peer,s.target.subunit,s.target.entry})) return false;
            for (std::size_t j=0;j<i;++j) if (std::strcmp(selection[j].key,s.key)==0 || selection[j].target==s.target) return false;
        }
#ifdef USE_ZEHNDER_COMFOAIR_RMI_OWNER
        if (!selection.empty() && (!parent_ || !parent_->bind_consumer(this,RmiConsumerKind::COMMAND,ZEHNDER_RMI_COMMAND_SESSION_CAPACITY))) return false;
#else
        if (!selection.empty()) return false;
#endif
        for (std::size_t i=0;i<selection.size();++i) selections_[i]=selection[i];
        configured_=true; return true;
    }
    bool configure_programs(const std::vector<ProgramDefinition> &definitions) {
        if (programs_configured_ || definitions.size()!=programs_.size()) return false;
        for (std::size_t i=0;i<definitions.size();++i) {
            const auto &d=definitions[i];
            if (!d.key || (d.kind!=ProgramKind::AUTO && d.kind!=ProgramKind::BALANCE) || d.first+d.count>steps_.size() || d.count!=(d.kind==ProgramKind::AUTO?5:2) ||
                d.a>=selections_.size() || d.b>=selections_.size() || (d.kind==ProgramKind::AUTO && d.c>=selections_.size())) return false;
            const auto &a=selections_[d.a].target; const auto &b=selections_[d.b].target;
            if (a.kind!=CommandTargetKind::TIMER || b.kind!=CommandTargetKind::TIMER || a.peer!=b.peer) return false;
            if (d.kind==ProgramKind::BALANCE) {
                if (a.subunit!=6 || a.entry!=1 || b.subunit!=7 || b.entry!=1) return false;
            } else {
                const auto &c=selections_[d.c].target;
                if (a.subunit!=1 || a.entry!=6 || b.subunit!=8 || b.entry!=1 || c.kind!=CommandTargetKind::TIMER ||
                    c.peer!=a.peer || c.subunit!=1 || c.entry!=1) return false;
            }
            for (std::size_t j=0;j<i;++j) if (programs_[j].definition.kind==d.kind || std::strcmp(programs_[j].definition.key,d.key)==0 ||
                (d.first<programs_[j].definition.first+programs_[j].definition.count && programs_[j].definition.first<d.first+d.count)) return false;
            programs_[i].definition=d;
        }
        programs_configured_=true; return true;
    }
    void setup() override { started_=true; if (!configured_ || (!programs_.empty() && !programs_configured_) || (!selections_.empty() && !parent_)) mark_failed(); }
    void loop() override {
#ifdef USE_ZEHNDER_COMFOAIR_RMI_OWNER
        if (parent_ && !dispatching_) parent_->poll();
#endif
    }
    bool add_outcome_callback(Callback cb,void *context) { return add_callback_(callbacks_,callback_count_,cb,context); }
    bool add_program_callback(Callback cb,void *context) { return add_callback_(program_callbacks_,program_callback_count_,cb,context); }
    bool enable_timer_ui_consumer() {
        return add_outcome_callback([](void *context,uint32_t handle) {
            auto *self=static_cast<ZehnderComfoAirCommand *>(context); CommandSnapshot value;
            if (!self->copy_outcome(handle,value)) return;
            for (const auto &s:self->selections_) if (s.ui_consumer && s.target==value.target) { self->consume_outcome(handle,value); return; }
        },this);
    }
    int find_selection(const char *key) const {
        if (key) for (std::size_t i=0;i<selections_.size();++i) if (std::strcmp(key,selections_[i].key)==0) return int(i);
        return -1;
    }
    CommandSubmitResult submit(const char *key,const CommandValue &value,ExplicitCommandIntent intent) {
        const int selected=find_selection(key);
        if (selected<0) return {CommandSubmitStatus::NO_SELECTION,0};
        if (!command_value_valid(selections_[selected],value) || !intent_valid_(intent)) return {CommandSubmitStatus::INVALID_ARGUMENT,0};
        const auto ready=ready_(); if (ready!=CommandSubmitStatus::ACCEPTED) return {ready,0};
#ifdef USE_ZEHNDER_COMFOAIR_RMI_OWNER
        if (pending_(std::size_t(selected))) return {CommandSubmitStatus::BUSY,0};
        const auto index=free_record_(); if (index==NONE) return {CommandSubmitStatus::NO_CAPACITY,0};
        auto &record=records_[index]; init_record_(record,std::size_t(selected),intent);
        uint32_t transaction=0;
        if (!parent_->allocate_transaction_(this,transaction)) { record={}; return {CommandSubmitStatus::NOT_READY,0}; }
        record.snapshot.handle=transaction; record.snapshot.requested=value;
        RepresentationValue encoded; encoded.representation=value.representation; encoded.numeric=value.numeric;
        const auto &target=selections_[selected].target;
        const auto result=parent_->start_set_(this,target.peer,{target.unit,target.subunit,target.entry,value.representation},encoded,transaction);
        if (result!=RmiStartResult::STARTED) { record={}; return {start_status_(result),0}; }
        return {CommandSubmitStatus::ACCEPTED,transaction};
#else
        return {CommandSubmitStatus::NOT_READY,0};
#endif
    }
    CommandSubmitResult submit_controller_action(const char *key,ExplicitControllerMutationIntent intent) {
        const int selected=find_selection(key);
        if (selected<0) return {CommandSubmitStatus::NO_SELECTION,0};
        const auto &s=selections_[selected];
        if (s.target.kind!=CommandTargetKind::CONTROLLER_ACTION || !intent.unknown_effects_acknowledged ||
            !intent_valid_(intent.command)) return {CommandSubmitStatus::INVALID_ARGUMENT,0};
        const auto ready=ready_(); if (ready!=CommandSubmitStatus::ACCEPTED) return {ready,0};
#ifdef USE_ZEHNDER_COMFOAIR_RMI_OWNER
        if (pending_(std::size_t(selected))) return {CommandSubmitStatus::BUSY,0};
        const auto index=free_record_(); if (index==NONE) return {CommandSubmitStatus::NO_CAPACITY,0};
        auto &record=records_[index]; init_record_(record,std::size_t(selected),intent.command);
        uint32_t transaction=0;
        if (!parent_->allocate_transaction_(this,transaction)) { record={}; return {CommandSubmitStatus::NOT_READY,0}; }
        record.snapshot.handle=transaction;
        const auto result=parent_->start_controller_action_(this,{s.target.peer,controller_action_identity(s.target.unit,s.target.entry)},transaction);
        if (result!=RmiStartResult::STARTED) { record={}; return {start_status_(result),0}; }
        return {CommandSubmitStatus::ACCEPTED,transaction};
#else
        return {CommandSubmitStatus::NOT_READY,0};
#endif
    }
    CommandSubmitResult submit_number(const char *key,float input,ExplicitCommandIntent intent) {
        const int selected=find_selection(key); if (selected<0) return {CommandSubmitStatus::NO_SELECTION,0};
        CommandValue value;
        if (!command_ui_value(selections_[selected].representation,input,value)) return {CommandSubmitStatus::INVALID_ARGUMENT,0};
        return submit(key,value,intent);
    }
    CommandSubmitResult submit_timer(const char *key,const TimerArguments &args,ExplicitCommandIntent intent) {
        const int selected=find_selection(key);
        if (selected<0) return {CommandSubmitStatus::NO_SELECTION,0};
        if (!timer_valid_(std::size_t(selected),args) || !intent_valid_(intent)) return {CommandSubmitStatus::INVALID_ARGUMENT,0};
        const auto ready=ready_(); if (ready!=CommandSubmitStatus::ACCEPTED) return {ready,0};
#ifdef USE_ZEHNDER_COMFOAIR_RMI_OWNER
        const auto index=free_record_(); if (index==NONE) return {CommandSubmitStatus::NO_CAPACITY,0};
        init_record_(records_[index],std::size_t(selected),intent); records_[index].snapshot.timer=args;
        RmiOutbound outbound;
        const auto status=prepare_timer_(index,outbound);
        if (status!=CommandSubmitStatus::ACCEPTED) { records_[index]={}; return {status,0}; }
        const auto handle=records_[index].snapshot.handle;
        parent_->transmit_action_(this,handle,outbound);
        return {CommandSubmitStatus::ACCEPTED,handle};
#else
        return {CommandSubmitStatus::NOT_READY,0};
#endif
    }
    bool copy_requested(const char *key,CommandSnapshot &out) const {
        const int i=find_selection(key); if (i<0 || !latest_[i].present) return false; out=latest_[i]; return true;
    }
    bool matches_target(const char *key,const CommandTarget &target) const { const int i=find_selection(key); return i>=0 && selections_[i].target==target; }
    bool copy_outcome(uint32_t handle,CommandSnapshot &out) const {
        for (const auto &r:records_) if (r.used && r.program==NONE && r.snapshot.handle==handle && r.snapshot.present && !r.snapshot.pending) { out=r.snapshot; return true; }
        return false;
    }
    bool consume_outcome(uint32_t handle,CommandSnapshot &out) {
        for (auto &r:records_) if (r.used && r.program==NONE && r.snapshot.handle==handle && r.snapshot.present && !r.snapshot.pending) { out=r.snapshot; r={}; return true; }
        return false;
    }
    bool cancel(uint32_t handle) {
#ifdef USE_ZEHNDER_COMFOAIR_RMI_OWNER
        if (parent_ && !dispatching_) for (const auto &r:records_) if (r.used && r.snapshot.handle==handle && r.snapshot.pending) return parent_->cancel_(this,handle);
#endif
        (void)handle; return false;
    }
    CommandSubmitResult begin_auto(const char *key,ExplicitCommandIntent intent) { return begin_program_(key,ProgramKind::AUTO,0,intent); }
    CommandSubmitResult submit_balance(const char *key,uint8_t mode,ExplicitCommandIntent intent) {
        if (mode>2) return {CommandSubmitStatus::INVALID_ARGUMENT,0};
        auto result=begin_program_(key,ProgramKind::BALANCE,mode,intent);
        if (!result.accepted()) return result;
        const auto index=program_index_(result.handle);
        bool admitted=false;
        const auto status=dispatch_pair_(index,0,admitted);
        if (status!=CommandSubmitStatus::ACCEPTED) abort_program_(index,status);
        else end_program(result.handle);
        if (!admitted) result.status=status;
        return result;
    }
    bool program_active(uint32_t token) const {
        const auto i=program_index_(token); return i!=NONE && !programs_[i].closed && programs_[i].failure==CommandSubmitStatus::ACCEPTED;
    }
    bool skip_auto(uint32_t token,uint8_t stage) {
        const auto i=program_index_(token);
        if (i==NONE || programs_[i].definition.kind!=ProgramKind::AUTO || !program_active(token)) return false;
        if (!auto_stage_ready_(i,stage) || stage==2 || stage==3) { abort_program_(i,CommandSubmitStatus::INVALID_ARGUMENT); return false; }
        steps_[programs_[i].definition.first+stage].state=ProgramChildState::SKIPPED; return true;
    }
    bool auto_step(uint32_t token,uint8_t stage) {
        const auto i=program_index_(token);
        if (i==NONE || programs_[i].definition.kind!=ProgramKind::AUTO || !program_active(token)) return false;
        if (!auto_stage_ready_(i,stage) || stage==2 || stage==3) { abort_program_(i,CommandSubmitStatus::INVALID_ARGUMENT); return false; }
        const auto ready=ready_(); if (ready!=CommandSubmitStatus::ACCEPTED) { abort_program_(i,ready); return false; }
        if (!program_active(token)) return false;
#ifdef USE_ZEHNDER_COMFOAIR_RMI_OWNER
        auto &step=steps_[programs_[i].definition.first+stage]; RmiOutbound outbound;
        const auto status=prepare_timer_(step.record,outbound);
        if (status!=CommandSubmitStatus::ACCEPTED) { abort_program_(i,status); return false; }
        const auto handle=records_[step.record].snapshot.handle;
        if (!parent_->transmit_action_(this,handle,outbound)) { abort_program_(i,CommandSubmitStatus::TRANSPORT_ERROR); return false; }
        return true;
#else
        abort_program_(i,CommandSubmitStatus::NOT_READY); return false;
#endif
    }
    bool auto_pair(uint32_t token) {
        const auto i=program_index_(token);
        if (i==NONE || programs_[i].definition.kind!=ProgramKind::AUTO || !program_active(token)) return false;
        if (!auto_stage_ready_(i,2)) { abort_program_(i,CommandSubmitStatus::INVALID_ARGUMENT); return false; }
        bool admitted=false; const auto status=dispatch_pair_(i,2,admitted);
        if (status!=CommandSubmitStatus::ACCEPTED) abort_program_(i,status);
        return status==CommandSubmitStatus::ACCEPTED;
    }
    bool end_program(uint32_t token) {
        const auto i=program_index_(token); if (i==NONE) return false;
        auto &p=programs_[i];
        for (unsigned s=0;s<p.definition.count;++s) if (steps_[p.definition.first+s].state==ProgramChildState::RESERVED) {
            abort_program_(i,CommandSubmitStatus::INVALID_ARGUMENT); return false;
        }
        p.closed=true; notify_program_(i); return true;
    }
    bool stop_program(uint32_t token) { const auto i=program_index_(token); if (i==NONE || programs_[i].closed) return false; abort_program_(i,CommandSubmitStatus::STOPPED); return true; }
    bool copy_program(uint32_t token,ProgramSnapshot &out) const {
        const auto i=program_index_(token); if (i==NONE) return false;
        const auto &p=programs_[i]; out={}; out.target=CommandTarget::program(p.definition.kind); out.handle=p.handle;
        out.origin=p.origin; out.count=p.definition.count; out.failure=p.failure; out.dispatch_closed=p.closed;
        out.complete=program_complete_(i);
        bool attempted=false;
        for (unsigned s=0;s<p.definition.count;++s) {
            const auto &step=steps_[p.definition.first+s]; const auto &snapshot=records_[step.record].snapshot;
            out.children[s]={step.state,snapshot}; attempted|=snapshot.attempted;
        }
        out.partial=attempted && p.failure!=CommandSubmitStatus::ACCEPTED; return true;
    }
    bool consume_program(uint32_t token,ProgramSnapshot &out) {
        const auto i=program_index_(token);
        if (i==NONE || programs_[i].release_requested || !program_complete_(i) || !copy_program(token,out)) return false;
        if (notifying_program_==i) { programs_[i].release_requested=true; return true; }
        release_program_(i); return true;
    }
    bool program_matches(const char *key,uint32_t token) const {
        const auto i=program_index_(token); return key && i!=NONE && std::strcmp(key,programs_[i].definition.key)==0;
    }
 private:
    void release_program_(std::size_t i) {
        const auto definition=programs_[i].definition;
        for (unsigned s=0;s<definition.count;++s) records_[steps_[definition.first+s].record]={};
        programs_[i]={}; programs_[i].definition=definition;
    }
    static constexpr std::size_t NONE=std::size_t(-1);
    struct Record { bool used=false; std::size_t selection=0,program=NONE; uint8_t stage=0; CommandSnapshot snapshot{}; };
    struct Observer { Callback callback=nullptr; void *context=nullptr; };
    struct Program { ProgramDefinition definition{}; bool used=false,closed=false,notified=false,release_requested=false; uint32_t handle=0; CommandOrigin origin=CommandOrigin::USER_ACTION; CommandSubmitStatus failure=CommandSubmitStatus::ACCEPTED; };
    struct Step { std::size_t record=NONE; ProgramChildState state=ProgramChildState::RESERVED; };
    static bool intent_valid_(ExplicitCommandIntent i) { return i.origin==CommandOrigin::USER_ACTION || i.origin==CommandOrigin::APPLICATION_ACTION; }
    template<std::size_t N> bool add_callback_(std::array<Observer,N> &list,std::size_t &count,Callback cb,void *context) {
        if (started_ || !cb || count==N) return false; list[count++]={cb,context}; return true;
    }
    CommandSubmitStatus ready_() {
        if (!started_ || is_failed() || !parent_) return CommandSubmitStatus::NOT_READY;
        if (dispatching_) return CommandSubmitStatus::BUSY;
#ifdef USE_ZEHNDER_COMFOAIR_RMI_OWNER
        parent_->poll(); return parent_->ready_(this)?CommandSubmitStatus::ACCEPTED:CommandSubmitStatus::NOT_READY;
#else
        return CommandSubmitStatus::NOT_READY;
#endif
    }
    static CommandSubmitStatus start_status_(RmiStartResult s) { return s==RmiStartResult::NO_SESSION || s==RmiStartResult::NO_SEQUENCE ? CommandSubmitStatus::BUSY : CommandSubmitStatus::NOT_READY; }
    std::size_t free_record_() const { for (std::size_t i=0;i<records_.size();++i) if (!records_[i].used) return i; return NONE; }
    bool pending_(std::size_t selected) const { for (const auto &r:records_) if (r.used && r.selection==selected && r.snapshot.pending) return true; return false; }
    bool timer_valid_(std::size_t selected,const TimerArguments &a) const {
        const auto &s=selections_[selected]; const auto &t=s.target;
        return t.kind==CommandTargetKind::TIMER && t.unit==21 && s.permission==CommandPermission::TIMER_SERVER_CHECK && timer_arguments_valid({t.peer,t.subunit,t.entry},a);
    }
    void init_record_(Record &r,std::size_t selected,ExplicitCommandIntent i) {
        r={}; r.used=true; r.selection=selected; r.snapshot.target=selections_[selected].target; r.snapshot.origin=i.origin;
        if (r.snapshot.target.kind==CommandTargetKind::TIMER) {
            r.snapshot.admission=CommandAdmission::ALLOW_SERVER_CHECK_REQUIRED; r.snapshot.obligation=ServerObligation::MODULE_READY;
        }
        if (r.snapshot.target.kind==CommandTargetKind::CONTROLLER_ACTION) {
            r.snapshot.action_condition=controller_action_condition(controller_action_identity(r.snapshot.target.unit,r.snapshot.target.entry));
            if (r.snapshot.action_condition!=ActionServerCondition::NONE) {
                r.snapshot.admission=CommandAdmission::ALLOW_SERVER_CHECK_REQUIRED;
                r.snapshot.obligation=ServerObligation::CONTROLLER_ACTION_CONDITION;
            }
        }
    }
#ifdef USE_ZEHNDER_COMFOAIR_RMI_OWNER
    CommandSubmitStatus prepare_timer_(std::size_t index,RmiOutbound &outbound) {
        auto &r=records_[index];
        if (!timer_valid_(r.selection,r.snapshot.timer)) return CommandSubmitStatus::INVALID_ARGUMENT;
        uint32_t handle=0; if (!parent_->allocate_transaction_(this,handle)) return CommandSubmitStatus::NOT_READY;
        r.snapshot.handle=handle; const auto &t=r.snapshot.target;
        return start_status_or_ok_(parent_->prepare_action_(this,{t.peer,t.subunit,t.entry},r.snapshot.timer,handle,outbound));
    }
    static CommandSubmitStatus start_status_or_ok_(RmiStartResult s) { return s==RmiStartResult::STARTED?CommandSubmitStatus::ACCEPTED:start_status_(s); }
#endif
    std::size_t program_index_(uint32_t token) const {
        if (token) for (std::size_t i=0;i<programs_.size();++i) if (programs_[i].used && programs_[i].handle==token) return i;
        return NONE;
    }
    CommandSubmitResult begin_program_(const char *key,ProgramKind kind,uint8_t mode,ExplicitCommandIntent intent) {
        if (!intent_valid_(intent)) return {CommandSubmitStatus::INVALID_ARGUMENT,0};
        std::size_t index=NONE;
        if (key) for (std::size_t i=0;i<programs_.size();++i) if (std::strcmp(key,programs_[i].definition.key)==0 && programs_[i].definition.kind==kind) index=i;
        if (index==NONE) return {CommandSubmitStatus::NO_SELECTION,0};
        const auto ready=ready_(); if (ready!=CommandSubmitStatus::ACCEPTED) return {ready,0};
        if (programs_[index].used) return {CommandSubmitStatus::BUSY,0};
        const auto definition=programs_[index].definition;
        std::size_t free=0; for (const auto &r:records_) free+=!r.used;
        if (free<definition.count) return {CommandSubmitStatus::NO_CAPACITY,0};
#ifdef USE_ZEHNDER_COMFOAIR_RMI_OWNER
        uint32_t handle=0; if (!parent_->allocate_transaction_(this,handle)) return {CommandSubmitStatus::NOT_READY,0};
        auto &p=programs_[index]; p={}; p.definition=definition; p.used=true; p.handle=handle; p.origin=intent.origin;
        for (uint8_t s=0;s<definition.count;++s) {
            const auto selected=kind==ProgramKind::BALANCE?(s==0?definition.a:definition.b):
                (s==0 || s==4?definition.a:s==3?definition.c:definition.b);
            const auto record=free_record_(); init_record_(records_[record],selected,intent);
            auto &r=records_[record]; r.program=index; r.stage=s;
            r.snapshot.timer=kind==ProgramKind::AUTO?(s==1?TimerArguments::enable(1):TimerArguments::disable()):
                ((s==0 && mode==1) || (s==1 && mode==2)?TimerArguments::enable(0,0xffffffff):TimerArguments::disable());
            steps_[definition.first+s]={record,ProgramChildState::RESERVED};
        }
        return {CommandSubmitStatus::ACCEPTED,handle};
#else
        return {CommandSubmitStatus::NOT_READY,0};
#endif
    }
    bool auto_stage_ready_(std::size_t i,uint8_t stage) const {
        const auto &p=programs_[i];
        if (stage>=p.definition.count || !program_active(p.handle) || steps_[p.definition.first+stage].state!=ProgramChildState::RESERVED) return false;
        for (uint8_t s=0;s<stage;++s) if (steps_[p.definition.first+s].state==ProgramChildState::RESERVED) return false;
        return true;
    }
    CommandSubmitStatus dispatch_pair_(std::size_t i,uint8_t stage,bool &admitted) {
        admitted=false; const auto token=programs_[i].handle;
        const auto ready=ready_(); if (ready!=CommandSubmitStatus::ACCEPTED) return ready;
        if (!program_active(token)) return CommandSubmitStatus::STOPPED;
#ifdef USE_ZEHNDER_COMFOAIR_RMI_OWNER
        auto &p=programs_[i]; auto &a=steps_[p.definition.first+stage]; auto &b=steps_[p.definition.first+stage+1];
        RmiOutbound first,second;
        auto status=prepare_timer_(a.record,first); if (status!=CommandSubmitStatus::ACCEPTED) return status;
        const auto ah=records_[a.record].snapshot.handle;
        status=prepare_timer_(b.record,second);
        if (status!=CommandSubmitStatus::ACCEPTED) { parent_->discard_action_(this,ah); return status; }
        const auto bh=records_[b.record].snapshot.handle;
        admitted=true;
        if (!parent_->transmit_action_(this,ah,first)) { parent_->discard_action_(this,bh); return CommandSubmitStatus::TRANSPORT_ERROR; }
        if (!parent_->transmit_action_(this,bh,second)) return CommandSubmitStatus::TRANSPORT_ERROR;
        return CommandSubmitStatus::ACCEPTED;
#else
        (void)i; (void)stage; return CommandSubmitStatus::NOT_READY;
#endif
    }
    void abort_program_(std::size_t i,CommandSubmitStatus reason) {
        auto &p=programs_[i]; p.failure=reason; p.closed=true;
        for (unsigned s=0;s<p.definition.count;++s) if (steps_[p.definition.first+s].state==ProgramChildState::RESERVED)
            steps_[p.definition.first+s].state=ProgramChildState::NOT_ATTEMPTED;
        notify_program_(i);
    }
    bool program_complete_(std::size_t i) const {
        const auto &p=programs_[i]; if (!p.closed) return false;
        for (unsigned s=0;s<p.definition.count;++s) {
            const auto state=steps_[p.definition.first+s].state;
            if (state==ProgramChildState::PENDING || state==ProgramChildState::RESERVED) return false;
        }
        return true;
    }
    void notify_program_(std::size_t i) {
        auto &p=programs_[i]; if (p.notified || !program_complete_(i)) return;
        p.notified=true; const auto handle=p.handle;
        const auto previous_program=notifying_program_; notifying_program_=i;
        const bool previous_dispatch=dispatching_; dispatching_=true;
        for (std::size_t j=0;j<program_callback_count_;++j) program_callbacks_[j].callback(program_callbacks_[j].context,handle);
        // All observers can copy this terminal program, even after its actual UI
        // consumer requests release. No callback can submit while dispatching.
        if (p.release_requested) release_program_(i);
        notifying_program_=previous_program;
        dispatching_=previous_dispatch;
    }
    bool on_rmi_started(uint32_t transaction) override {
        for (auto &r:records_) if (r.used && r.snapshot.handle==transaction) {
            r.snapshot.present=true; r.snapshot.pending=true; r.snapshot.attempted=true; r.snapshot.phase=CommandPhase::PENDING;
            r.snapshot.submitted_ms=esphome::millis(); latest_[r.selection]=r.snapshot;
            if (r.program!=NONE) steps_[programs_[r.program].definition.first+r.stage].state=ProgramChildState::PENDING;
            return true;
        }
        return false;
    }
    bool on_rmi_completed(const RmiOutcome &outcome,const uint8_t *,std::size_t,const ValidatedReadValue *,std::size_t) override {
        if (dispatching_ || (outcome.kind!=RmiRequestKind::SET && outcome.kind!=RmiRequestKind::ACTION)) return false;
        for (auto &r:records_) if (r.used && r.snapshot.handle==outcome.transaction) {
            r.snapshot.outcome=outcome; r.snapshot.pending=false; r.snapshot.phase=command_phase_for_outcome(outcome);
            r.snapshot.operation_pre_mutation_rejected=timer_pre_mutation_rejected(r.snapshot);
            if (latest_[r.selection].handle==r.snapshot.handle) latest_[r.selection]=r.snapshot;
            const auto handle=r.snapshot.handle; const auto program=r.program;
            if (program!=NONE) {
                steps_[programs_[program].definition.first+r.stage].state=ProgramChildState::TERMINAL; notify_program_(program);
            } else {
                dispatching_=true;
                for (std::size_t j=0;j<callback_count_;++j) callbacks_[j].callback(callbacks_[j].context,handle);
                dispatching_=false;
            }
            return true; // Observers may have consumed the record/program.
        }
        return false;
    }
    ZehnderComfoAirRmi *parent_=nullptr;
    std::array<CommandSelection,ZEHNDER_COMMAND_SELECTION_CAPACITY> selections_{};
    std::array<CommandSnapshot,ZEHNDER_COMMAND_SELECTION_CAPACITY> latest_{};
    std::array<Record,ZEHNDER_COMMAND_OUTCOME_CAPACITY> records_{};
    std::array<Observer,ZEHNDER_COMMAND_CALLBACK_CAPACITY> callbacks_{};
    std::array<Program,ZEHNDER_COMMAND_PROGRAM_CAPACITY> programs_{};
    std::array<Step,ZEHNDER_COMMAND_PROGRAM_CHILD_CAPACITY> steps_{};
    std::array<Observer,ZEHNDER_COMMAND_PROGRAM_CALLBACK_CAPACITY> program_callbacks_{};
    std::size_t callback_count_=0,program_callback_count_=0;
    std::size_t notifying_program_=NONE;
    bool configured_=false,programs_configured_=false,started_=false,dispatching_=false;
};
class CommandOutcomeTrigger : public esphome::Trigger<uint32_t> {
 public:
    explicit CommandOutcomeTrigger(ZehnderComfoAirCommand *parent) {
        parent->add_outcome_callback([](void *context,uint32_t handle) { static_cast<CommandOutcomeTrigger *>(context)->trigger(handle); },this);
    }
};
class ProgramOutcomeTrigger : public esphome::Trigger<uint32_t> {
 public:
    explicit ProgramOutcomeTrigger(ZehnderComfoAirCommand *parent) {
        parent->add_program_callback([](void *context,uint32_t handle) { static_cast<ProgramOutcomeTrigger *>(context)->trigger(handle); },this);
    }
};
}
