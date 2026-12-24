#pragma once
#include "../model/project.h"
#include <atomic>
#include <functional>

namespace cutora {

// Small copies of demanding videos, used while playing and scrubbing. Pictures
// at rest and exports always come from the original.
bool needsProxy(const Media &m);
QString proxyPath(const QString &original); // where its copy belongs, whether it exists or not

struct ProxyJob {
    std::function<void(double)> progress;    // finished share, 0..1
    std::function<bool()> hold;              // true: wait, the computer is needed for something else
    const std::atomic_bool *cancel = nullptr;
};
// Blocks until the copy exists. False if cancelled or impossible (`error` is empty when cancelled).
bool makeProxy(const QString &original, const QString &to, const ProxyJob &job, QString *error = nullptr);

} // namespace cutora
