#pragma once
#include "coop_parent_event.h"
#include <deque>
#include <set>
#include <limits>

namespace coop_world {
// Standalone host observer. Does not authorize owners or mutate the engine.
// Caller validates common-domain identities before commit and captures full
// state AFTER the corresponding runtime handler/callbacks have returned.
class ParentCommitQueue {
    struct Life { uint32_t parent;uint8_t max_uses; };
    struct Pending {
        uint64_t ticket;uint32_t life,previous,parent,started;
        bool ready=false;ParentEvent event;std::vector<uint8_t> root_bundle;
    };
    Scope scope_;
    std::map<uint32_t,Life> lives_;
    std::deque<Pending> pending_;
    size_t limit_;
    uint32_t timeout_;
    uint64_t next_ticket_=1;
    bool failed_=false;
    bool reject(){failed_=true;return false;}
public:
    explicit ParentCommitQueue(size_t limit=256,uint32_t timeout=5000):limit_(limit),timeout_(timeout){}
    // Tickets never recycle on clear, including a re-begin with the same Scope.
    void clear(){scope_={};lives_.clear();pending_.clear();failed_=false;}
    bool active()const{return scope_.valid();}
    bool failed()const{return failed_;}
    size_t pending()const{return pending_.size();}
    bool pending_life(uint32_t life)const {
        for(const auto& p:pending_)if(p.life==life)return true;
        return false;
    }
    bool committed_parent(uint32_t life,uint32_t& parent)const {
        const auto i=lives_.find(life);if(failed_ || !active() || i==lives_.end())return false;
        parent=i->second.parent;return true;
    }
    bool add(const Scope& scope,const SelectedState& state) {
        if(!active()||failed_||!(scope==scope_)||state.section!=2||!state.valid()||state.uses>state.max_uses||
            state.condition<0||state.condition>1||(!state.parent_life&&!initial_pose_rigid(state.pose))||lives_.size()>=65535)return reject();
        return lives_.emplace(state.life,Life{state.parent_life,state.max_uses}).second||reject();
    }
    bool remove(const Scope& scope,uint32_t life) {
        if(!active()||failed_||!(scope==scope_)||pending_life(life))return reject();
        for(const auto& item:lives_)if(item.second.parent==life)return reject();
        lives_.erase(life);return true;
    }
    bool receipt(const Scope& scope,uint32_t life,uint32_t previous,uint32_t parent,uint64_t& ticket)const {
        if(failed_ || !active() || !(scope==scope_))return false;
        for(const auto& p:pending_)if(p.life==life && !p.ready) {
            if(p.previous!=previous || p.parent!=parent)return false;
            ticket=p.ticket;return true;
        }
        return false;
    }
    bool begin(const Scope& scope,const std::vector<SelectedState>& selected) {
        if(active() || failed_ || !scope.valid() || !limit_ || limit_>4096 || !timeout_ || timeout_>=0x80000000u || selected.size()>65535)return reject();
        std::map<uint32_t,Life> lives;std::set<uint32_t> ids;
        for(const auto& s:selected) {
            if(!s.valid() || !ids.insert(s.life).second || (!s.parent_life && !initial_pose_rigid(s.pose)))return reject();
            if(s.section!=2)continue;
            if(s.uses>s.max_uses || s.condition<0 || s.condition>1 || !lives.emplace(s.life,Life{s.parent_life,s.max_uses}).second)return reject();
        }
        scope_=scope;lives_=std::move(lives);return true;
    }
    // Each successful server commit gets a distinct receipt, including A->0->A.
    bool commit(const Scope& scope,uint32_t life,uint32_t previous,uint32_t parent,uint32_t now,uint64_t& ticket,std::vector<uint8_t> root_bundle={}) {
        if(failed_ || !active() || !(scope==scope_) || pending_.size()>=limit_ ||
            !next_ticket_ || next_ticket_==(std::numeric_limits<uint64_t>::max)())return reject();
        const auto found=lives_.find(life);
        if(found==lives_.end() || found->second.parent!=previous || previous==parent || life==parent)return reject();
        Pending p;p.ticket=next_ticket_;p.life=life;p.previous=previous;p.parent=parent;p.started=now;
        p.root_bundle=std::move(root_bundle);pending_.push_back(std::move(p));found->second.parent=parent;ticket=next_ticket_++;return true;
    }
    // Complete in runtime order per life. Other lives may finish out of order,
    // but may not overtake an earlier server commit when appended to the journal.
    bool complete(const Scope& scope,uint64_t ticket,const SelectedState& state) {
        if(failed_ || !active() || !(scope==scope_))return reject();
        for(auto& p:pending_) {
            if(p.life!=state.life || p.ready)continue;
            if(p.ticket!=ticket || p.parent!=state.parent_life)return reject();
            ParentEvent e{p.previous,state};
            if(!parent_event_valid(e) || state.max_uses!=lives_.at(state.life).max_uses)return reject();
            p.event=e;p.ready=true;return true;
        }
        return reject();
    }
    const std::vector<uint8_t>* root_bundle(uint64_t ticket)const {
        if(pending_.empty() || pending_.front().ticket!=ticket)return nullptr;
        return &pending_.front().root_bundle;
    }
    bool poll(uint32_t now) {
        if(failed_ || !active())return reject();
        for(const auto& p:pending_)if(!p.ready && uint32_t(now-p.started)>=timeout_)return reject();
        return true;
    }
    // Writer is a non-reentrant journal append, not a runtime callback. Earlier
    // successful appends are NOT rolled back if a later append fails.
    template<class Writer> bool drain(const Scope& scope,Writer append) {
        if(failed_ || !active() || !(scope==scope_))return reject();
        while(!pending_.empty() && pending_.front().ready) {
            const auto& p=pending_.front();
            if(!append(p.ticket,static_cast<const ParentEvent&>(p.event)))return reject();
            pending_.pop_front();
        }
        return true;
    }
};
}
