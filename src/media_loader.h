#pragma once
#include "texture.h"
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace baktsiu {
// Only the worker touches unpublished textures. The UI owns them after take().
class MediaLoader {
  public:
    struct Request {
        int side;
        uint64_t generation;
        std::string path;
    };
    struct Result {
        Request request;
        TextureSPtr texture;
        bool animated;
        bool linear;
    };
    MediaLoader();
    ~MediaLoader();
    void request(Request job);
    std::deque<Result> take();

  private:
    void run();
    std::mutex mutex;
    std::condition_variable ready;
    std::deque<Request> jobs;
    std::deque<Result> results;
    bool stopping = false;
    std::thread worker;
};
} // namespace baktsiu
