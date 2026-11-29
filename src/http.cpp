#include "http.hpp"
#include "version.hpp"
#include <algorithm>
#include <cstdlib>
#include <stdexcept>
namespace machess {
struct Http::Task {
    unsigned id = 0;
    CURL *easy = nullptr;
    curl_slist *headers = nullptr;
    Request request;
    Response response;
    std::function<void(const std::string &)> chunk;
    std::function<void(Response)> done;
    std::string incoming;
    bool overflow = false;
    int64_t last_data = 0;
    ~Task() {
        if (easy)
            curl_easy_cleanup(easy);
        if (headers)
            curl_slist_free_all(headers);
    }
    static size_t write(char *data, size_t sz, size_t count, void *p) {
        auto &t = *static_cast<Task *>(p);
        size_t n = sz * count;
        if (t.incoming.size() + n > (t.request.stream ? 1048576 : 4194304) ||
            t.response.body.size() + t.incoming.size() + n > 4194304) {
            t.overflow = true;
            return 0;
        }
        try {
            t.incoming.append(data, n);
            t.last_data = monotonic_ms();
        } catch (...) {
            return 0;
        }
        return n;
    }
    static size_t header(char *data, size_t sz, size_t count, void *p) {
        auto &t = *static_cast<Task *>(p);
        size_t n = sz * count;
        try {
            std::string h(data, n);
            std::transform(h.begin(), h.end(), h.begin(),
                           [](unsigned char c) { return std::tolower(c); });
            if (h.rfind("retry-after:", 0) == 0)
                t.response.retry_after = std::clamp(std::atoi(h.c_str() + 12), 0, 3600);
        } catch (...) {
            return 0;
        }
        return n;
    }
};
Http::Http(std::string base) : base_(std::move(base)) {
    if (base_ != "https://lichess.org" && base_.rfind("http://127.0.0.1:", 0) != 0)
        throw std::runtime_error("Недопустимый адрес API");
    static const auto global = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (global != CURLE_OK)
        throw std::runtime_error("Не удалось запустить curl");
    multi_ = curl_multi_init();
    if (!multi_)
        throw std::runtime_error("Не удалось создать curl multi");
}
Http::~Http() {
    for (auto &kv : tasks_)
        if (kv.second->easy)
            curl_multi_remove_handle(multi_, kv.second->easy);
    tasks_.clear();
    curl_multi_cleanup(multi_);
}
unsigned Http::start(Request request, std::function<void(const std::string &)> chunk,
                     std::function<void(Response)> done) {
    if (request.path.empty() || request.path[0] != '/' ||
        request.path.find_first_of("\r\n") != std::string::npos)
        throw std::runtime_error("Недопустимый путь запроса");
    auto t = std::make_unique<Task>();
    unsigned id = next_++;
    t->id = id;
    t->request = std::move(request);
    t->chunk = std::move(chunk);
    t->done = std::move(done);
    tasks_[id] = std::move(t);
    return id;
}
void Http::activate(Task &t) {
    t.last_data = monotonic_ms();
    t.easy = curl_easy_init();
    if (!t.easy)
        throw std::runtime_error("Не удалось создать запрос");
    auto e = t.easy;
    curl_easy_setopt(e, CURLOPT_URL, (base_ + t.request.path).c_str());
    curl_easy_setopt(e, CURLOPT_USERAGENT, "Machess/" MACHESS_VERSION " (https://github.com/p0lymatic/Machess)");
    curl_easy_setopt(e, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(e, CURLOPT_SSL_VERIFYHOST, 2L);
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(e, CURLOPT_PROTOCOLS_STR, base_ == "https://lichess.org" ? "https" : "http");
#else
    curl_easy_setopt(e, CURLOPT_PROTOCOLS,
                     long(base_ == "https://lichess.org" ? CURLPROTO_HTTPS : CURLPROTO_HTTP));
#endif
    curl_easy_setopt(e, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(e, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(e, CURLOPT_CONNECTTIMEOUT_MS, 10000L);
    curl_easy_setopt(e, CURLOPT_TIMEOUT_MS, t.request.stream ? 0L : 20000L);
    if (!t.request.stream) {
        curl_easy_setopt(e, CURLOPT_LOW_SPEED_LIMIT, 1L);
        curl_easy_setopt(e, CURLOPT_LOW_SPEED_TIME, 15L);
    }
    curl_easy_setopt(e, CURLOPT_WRITEFUNCTION, &Task::write);
    curl_easy_setopt(e, CURLOPT_WRITEDATA, &t);
    curl_easy_setopt(e, CURLOPT_HEADERFUNCTION, &Task::header);
    curl_easy_setopt(e, CURLOPT_HEADERDATA, &t);
    t.headers = curl_slist_append(t.headers, t.request.stream ? "Accept: application/x-ndjson"
                                                              : "Accept: application/json");
    if (!t.request.token.empty())
        t.headers =
            curl_slist_append(t.headers, ("Authorization: Bearer " + t.request.token).c_str());
    if (t.request.method == "POST") {
        t.headers = curl_slist_append(t.headers, "Content-Type: application/x-www-form-urlencoded");
        curl_easy_setopt(e, CURLOPT_POST, 1L);
        curl_easy_setopt(e, CURLOPT_POSTFIELDS, t.request.body.c_str());
        curl_easy_setopt(e, CURLOPT_POSTFIELDSIZE, long(t.request.body.size()));
    }
    curl_easy_setopt(e, CURLOPT_HTTPHEADER, t.headers);
    curl_multi_add_handle(multi_, e);
}
void Http::remove(unsigned id) {
    auto i = tasks_.find(id);
    if (i == tasks_.end())
        return;
    if (i->second->easy)
        curl_multi_remove_handle(multi_, i->second->easy);
    tasks_.erase(i);
}
void Http::cancel(unsigned id) {
    auto i = tasks_.find(id);
    if (i == tasks_.end())
        return;
    auto done = std::move(i->second->done);
    remove(id);
    if (done) {
        Response r;
        r.cancelled = true;
        done(std::move(r));
    }
}
void Http::cancel_all() {
    std::vector<unsigned> ids;
    for (auto &kv : tasks_)
        ids.push_back(kv.first);
    for (auto id : ids)
        cancel(id);
}
void Http::pump() {
    if (!cooldown_remaining()) {
        int short_active = 0, streams = 0;
        for (auto &kv : tasks_)
            if (kv.second->easy)
                (kv.second->request.stream ? streams : short_active)++;
        for (auto &kv : tasks_) {
            auto &t = *kv.second;
            if (t.easy)
                continue;
            if (t.request.stream) {
                if (streams >= 2)
                    continue;
                streams++;
            } else {
                if (short_active)
                    continue;
                short_active++;
            }
            activate(t);
        }
    }
    int running = 0;
    curl_multi_perform(multi_, &running);
    // Deliver chunks after curl returns, so callbacks may safely cancel or start requests.
    std::vector<unsigned> ids;
    for (auto &kv : tasks_)
        ids.push_back(kv.first);
    for (auto id : ids) {
        auto i = tasks_.find(id);
        if (i == tasks_.end())
            continue;
        auto &t = *i->second;
        if (!t.easy || t.incoming.empty())
            continue;
        long status = 0;
        curl_easy_getinfo(t.easy, CURLINFO_RESPONSE_CODE, &status);
        t.response.status = status;
        auto bytes = std::move(t.incoming);
        t.incoming.clear();
        if (t.request.stream && status == 200 && t.chunk) {
            try {
                auto callback = t.chunk;
                callback(bytes);
            } catch (const std::exception &e) {
                auto again = tasks_.find(id);
                if (again != tasks_.end()) {
                    again->second->response.error = e.what();
                }
            }
        } else
            t.response.body += bytes;
    }
    int left = 0;
    std::vector<std::pair<unsigned, CURLcode>> completed;
    while (auto msg = curl_multi_info_read(multi_, &left))
        if (msg->msg == CURLMSG_DONE)
            for (auto &kv : tasks_)
                if (kv.second->easy == msg->easy_handle)
                    completed.push_back({kv.first, msg->data.result});
    for (auto &kv : tasks_)
        if (kv.second->easy && kv.second->request.stream &&
            monotonic_ms() - kv.second->last_data > 30000)
            kv.second->response.error = "Поток не отвечает";
    // Parser errors terminate a stream and enter the same reconnect path as transport errors.
    for (auto &kv : tasks_)
        if (!kv.second->response.error.empty() &&
            std::none_of(completed.begin(), completed.end(),
                         [&](auto x) { return x.first == kv.first; }))
            completed.push_back({kv.first, CURLE_WRITE_ERROR});
    for (auto c : completed) {
        auto i = tasks_.find(c.first);
        if (i == tasks_.end())
            continue;
        auto &t = *i->second;
        long status = 0;
        curl_easy_getinfo(t.easy, CURLINFO_RESPONSE_CODE, &status);
        t.response.status = status;
        if (c.second != CURLE_OK && t.response.error.empty())
            t.response.error = t.overflow
                                   ? "Превышен размер ответа"
                                   : std::string("Сетевая ошибка: ") + curl_easy_strerror(c.second);
        if (status == 429)
            cooldown_ = monotonic_ms() + retry_delay(0, 429, t.response.retry_after);
        auto result = std::move(t.response);
        auto done = std::move(t.done);
        remove(c.first);
        if (done)
            done(std::move(result));
    }
}
} // namespace machess
