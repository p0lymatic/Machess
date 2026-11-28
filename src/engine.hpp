#pragma once
#include "session.hpp"
#include "model.hpp"
#include "evaluation.hpp"
#include <functional>
#include <map>
namespace machess {
struct EngineReply { unsigned generation; std::string uci; std::optional<Evaluation> evaluation; };
// Polled from the GTK main loop; no synchronous reads/waits or shell.
class Uci {
    enum class Phase { Off, Uci, ReadyWait, Ready, Search } phase_ = Phase::Off;
    struct Option { std::string type, choices; int min=0, max=0; };
    std::map<std::string,Option> options_;
    int pid_=-1, input_=-1, output_=-1, stderr_=-1;
    std::vector<int> retiring_;
    std::string pending_, buffer_;
    EngineSettings settings_;
    unsigned generation_=0;
    int handshake_ms_;
    int64_t deadline_=0;
    Board position_;
    bool analysis_=false;
    std::optional<Evaluation> evaluation_;
    std::map<std::string,Evaluation> analysis_lines_;
    std::optional<EngineReply> result_;
    void send(const std::string&);
    void line(const std::string&);
    void fail(const std::string&);
    void configure();
  public:
    std::string error, identity;
    int skill=0;
    explicit Uci(int handshake_ms=8000):handshake_ms_(handshake_ms) {}
    ~Uci();
    Uci(const Uci&)=delete;
    Uci& operator=(const Uci&)=delete;
    static std::string discover();
    void start(const EngineSettings&, unsigned generation, bool analysis=false);
    void search(const Session&,unsigned generation);
    void analyse(const Session& completed, size_t ply, unsigned generation);
    void tick();
    void stop();
    bool ready() const {return phase_==Phase::Ready;}
    bool active() const {return phase_!=Phase::Off;}
    bool searching() const {return phase_==Phase::Search;}
    bool has_result() const {return bool(result_);}
    bool reaped() const {return pid_<0 && retiring_.empty();}
    std::optional<EngineReply> take() {auto r=result_;result_.reset();return r;}
};
} // namespace machess
