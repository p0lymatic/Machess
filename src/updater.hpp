#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
namespace machess {
bool update_newer(const std::string&, const std::string&);
bool update_asset_url(const std::string&, const std::string& version, const std::string& name);
bool update_redirect_url(const std::string&);
enum class UpdateState { Idle, Checking, Current, NoRelease, Unsupported, Available, Downloading, Ready, Cancelled, Error };
struct UpdateOffer { std::string version, name, url, sha256; size_t size=0; };
// Separate unauthenticated transport; tick is called only by the owning GTK thread.
class Updater {
    struct Work;
    std::unique_ptr<Work> work_;
    std::thread worker_;
    std::string directory_, platform_, arch_, endpoint_, package_;
    int directory_fd_=-1;
    bool automatic_=true;
    int64_t last_check_=0, retry_until_=0;
    UpdateState state_=UpdateState::Idle;
    std::string message_;
    UpdateOffer offer_;
    void launch(bool download);
    void save_preferences();
  public:
    Updater(std::string directory, std::string platform, std::string architecture,
            std::string fixture_endpoint={});
    ~Updater();
    Updater(const Updater&)=delete;
    bool startup(int64_t now);
    bool automatic() const {return automatic_;}
    void set_automatic(bool);
    void check();
    void download();
    void cancel();
    void tick();
    bool busy() const;
    double progress() const;
    UpdateState state() const {return state_;}
    std::string message() const;
    const UpdateOffer& offer() const {return offer_;}
    const std::string& package_path() const {return package_;}
    // Explicit user action only. Empty handler dispatches to the registered Debian MIME handler.
    bool install(std::function<bool(const std::string&)> handler={});
};
}
