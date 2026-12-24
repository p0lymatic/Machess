#pragma once
#include <cstddef>
#include <memory>
#include <string>
#include <thread>
#include <vector>
namespace machess {
struct EngineAsset { std::string version, arch, name, url, sha256; size_t size=0; };
enum class EngineStoreState { Idle, Checking, Downloading, Ready, Cancelled, Error };
// Stockfish binary store; tick() is called only by the owning GTK thread.
class EngineStore {
    struct Work;
    std::unique_ptr<Work> work_;
    std::thread worker_;
    std::string directory_, arch_, endpoint_;
    int directory_fd_=-1;
    EngineStoreState state_=EngineStoreState::Idle;
    std::string message_, selected_;
    std::vector<EngineAsset> versions_;
    void launch(bool downloading, const EngineAsset& asset);
    bool installed_version(const std::string& version) const;
    void load_selection();
    void save_selection(const std::string& version, const std::string& path);
  public:
    EngineStore(std::string directory, std::string architecture, std::string fixture_endpoint={});
    ~EngineStore();
    EngineStore(const EngineStore&)=delete;
    EngineStore& operator=(const EngineStore&)=delete;
    void check();
    bool download(const std::string& version);
    void cancel();
    void tick();
    bool busy() const {return work_!=nullptr;}
    double progress() const;
    EngineStoreState state() const {return state_;}
    std::string message() const;
    const std::vector<EngineAsset>& versions() const {return versions_;}
    std::vector<std::string> installed() const;
    bool select(const std::string& version);
    std::string selected() const;
    std::string executable() const;
    std::string installed_executable(const std::string& version) const;
    static std::string executable_for(const std::string& directory, const std::string& version);
};
}
