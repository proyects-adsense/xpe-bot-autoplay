#pragma once

#include <atomic>
#include <mutex>
#include <thread>

namespace xpe::internal::schema {

class Resolver final {
public:
    static Resolver& Instance();

    void RequestRefresh();   // no bloquea; lanza worker si no está ocupado
    void RefreshNow();       // bloqueante, para diagnóstico
    void Shutdown();
    void Join();
    bool Busy() const noexcept;

private:
    void Worker();

    std::atomic_bool requested_{false};
    std::atomic_bool busy_{false};
    std::atomic_bool stop_{false};
    std::thread worker_;
    std::mutex workerMutex_;
};

}  // namespace xpe::internal::schema
