#include "media_loader.h"
#include <GLFW/glfw3.h>
#include <algorithm>

namespace baktsiu {
MediaLoader::MediaLoader() : worker(&MediaLoader::run, this) {}
MediaLoader::~MediaLoader() {
    {
        std::lock_guard lock(mutex);
        stopping = true;
    }
    ready.notify_one();
    worker.join();
}
void MediaLoader::request(Request job) {
    std::lock_guard lock(mutex);
    std::erase_if(jobs, [&](const auto &old) { return old.side == job.side; });
    jobs.push_back(std::move(job));
    ready.notify_one();
}
std::deque<MediaLoader::Result> MediaLoader::take() {
    std::lock_guard lock(mutex);
    std::deque<Result> batch;
    batch.swap(results);
    return batch;
}
void MediaLoader::run() {
    for (;;) {
        Request job;
        {
            std::unique_lock lock(mutex);
            ready.wait(lock, [&] { return stopping || !jobs.empty(); });
            if (stopping)
                return;
            job = std::move(jobs.front());
            jobs.pop_front();
        }
        Result result{job, {}, false, false};
        try {
            auto type = Texture::getImageType(job.path);
            auto texture = createTextureForFile(job.path);
            if (texture->loadFromFile(job.path)) {
                result.texture = std::move(texture);
                result.animated = result.texture->animated();
                result.linear = type == ImageType::HDR || type == ImageType::OPENEXR;
            }
        } catch (const std::exception &) {
            result.texture.reset();
        }
        {
            std::lock_guard lock(mutex);
            results.push_back(std::move(result));
        }
        glfwPostEmptyEvent();
    }
}
} // namespace baktsiu
