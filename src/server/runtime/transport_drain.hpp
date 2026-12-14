#pragma once

namespace ep45::runtime {

// Used on the single transport io_context thread only. Records *real*
// completion notifications, not socket-close requests or elapsed deadlines.
// Does not own the transport, its DB work, or any future live-world owner.
class TransportDrain {
public:
    enum class Endpoint { login, world };
    enum class State { idle, pending, complete, failed, absent };
    explicit TransportDrain(bool has_world) noexcept
        : TransportDrain(true,has_world) {}
    // Both listeners can be absent after a construction failure. An absent
    // endpoint means no transport ever existed, not an inferred stop receipt.
    TransportDrain(bool has_login,bool has_world) noexcept
        : login_(has_login ? State::idle : State::absent),
          world_(has_world ? State::idle : State::absent) {}

    bool begin() noexcept {
        if (started_) return false;
        started_ = true;
        if (login_ != State::absent) login_ = State::pending;
        if (world_ != State::absent) world_ = State::pending;
        return true;
    }
    bool report(Endpoint endpoint, bool ok) noexcept {
        auto& state = endpoint == Endpoint::login ? login_ : world_;
        if (state != State::pending) return false;
        state = ok ? State::complete : State::failed;
        return true;
    }
    // A stop submission is not a completion. Retry rejected submissions
    // without publishing a terminal state or installing duplicate callbacks.
    // The submitter either accepts the callback or throws before acceptance.
    template<class Submit> bool request(Endpoint endpoint, Submit&& submit) noexcept {
        auto& pending = endpoint == Endpoint::login ? login_submitted_ : world_submitted_;
        if (state(endpoint) != State::pending || pending) return true;
        pending = true;
        try {
            submit();
            return true;
        } catch (...) {
            if (state(endpoint) == State::pending) pending = false;
            return false;
        }
    }
    State state(Endpoint endpoint) const noexcept {
        return endpoint == Endpoint::login ? login_ : world_;
    }
    bool terminal() const noexcept {
        return started_ && finished(login_) && finished(world_);
    }
    bool successful() const noexcept {
        return terminal() && (login_ == State::complete || login_ == State::absent) &&
            (world_ == State::complete || world_ == State::absent);
    }
private:
    static bool finished(State value) noexcept {
        return value == State::complete || value == State::failed || value == State::absent;
    }
    bool started_ = false;
    bool login_submitted_ = false, world_submitted_ = false;
    State login_ = State::idle;
    State world_;
};

}
