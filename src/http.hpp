#pragma once
#include "protocol.hpp"
#include <curl/curl.h>
#include <memory>
namespace machess {
struct Request {
    std::string method = "GET", path, body, token;
    bool stream = false;
};
struct Response {
    int status = 0, retry_after = 0;
    std::string body, error;
    bool cancelled = false;
    bool ok() const { return status >= 200 && status < 300 && error.empty() && !cancelled; }
};
class Http {
    struct Task;
    CURLM *multi_;
    std::string base_;
    unsigned next_ = 1;
    int64_t cooldown_ = 0;
    std::map<unsigned, std::unique_ptr<Task>> tasks_;
    void remove(unsigned id);
    void activate(Task &task);

  public:
    explicit Http(std::string base = "https://lichess.org");
    ~Http();
    Http(const Http &) = delete;
    Http &operator=(const Http &) = delete;
    unsigned start(Request request, std::function<void(const std::string &)> chunk,
                   std::function<void(Response)> done);
    void cancel(unsigned id);
    void cancel_all();
    void pump();
    int64_t cooldown_remaining() const { return std::max(int64_t(0), cooldown_ - monotonic_ms()); }
    bool idle() const { return tasks_.empty(); }
};
} // namespace machess
