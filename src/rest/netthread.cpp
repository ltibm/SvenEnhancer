#include "netthread.h"
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>
#ifndef _WIN32
#include <csignal>
#include <pthread.h>
#endif

namespace
{
    // how often sockets are serviced while something is in progress
    constexpr auto PollInterval = std::chrono::milliseconds(5);

    std::mutex g_Mutex; // guards the three members below
    std::condition_variable g_Wake;
    std::vector<std::shared_ptr<NetTask>> g_Incoming;
    bool g_Woken = false;
    bool g_Stop = false;

    // a pointer, so that exiting without Shutdown() does not call std::terminate
    std::thread* g_Thread = nullptr;

    void Run()
    {
#ifndef _WIN32
        // A write to a dropped TLS socket must not kill the server process.
        sigset_t blocked;
        sigemptyset(&blocked);
        sigaddset(&blocked, SIGPIPE);
        pthread_sigmask(SIG_BLOCK, &blocked, nullptr);
#endif
        CURLM* multi = CurlFn._curl_multi_init();
        std::vector<std::shared_ptr<NetTask>> active;

        while (true)
        {
            std::vector<std::shared_ptr<NetTask>> incoming;
            {
                std::unique_lock<std::mutex> lock(g_Mutex);
                const auto ready = [] { return g_Stop || g_Woken || !g_Incoming.empty(); };
                if (active.empty())
                    g_Wake.wait(lock, ready);
                else
                    g_Wake.wait_for(lock, PollInterval, ready);
                g_Woken = false;
                if (g_Stop)
                    break;
                incoming.swap(g_Incoming);
            }

            for (auto& task : incoming)
                if (task->Start(multi))
                    active.push_back(std::move(task));

            int running = 0;
            CurlFn._curl_multi_perform(multi, &running);

            int left = 0;
            while (CURLMsg* message = CurlFn._curl_multi_info_read(multi, &left))
            {
                if (message->msg != CURLMSG_DONE)
                    continue;
                // copied first: Done() may remove the handle, which frees the message
                CURL* curl = message->easy_handle;
                const CURLcode code = message->data.result;
                NetTask* task = nullptr;
                CurlFn._curl_easy_getinfo(curl, CURLINFO_PRIVATE, &task);
                if (task)
                    task->Done(multi, code);
            }

            std::erase_if(active, [multi](const std::shared_ptr<NetTask>& task) { return !task->Tick(multi); });
        }

        {
            std::lock_guard<std::mutex> lock(g_Mutex);
            g_Incoming.clear();
        }
        for (auto& task : active)
            task->Cancel(multi);
        CurlFn._curl_multi_cleanup(multi);
    }
}

void NetThread::Submit(std::shared_ptr<NetTask> task)
{
    {
        std::lock_guard<std::mutex> lock(g_Mutex);
        g_Incoming.push_back(std::move(task));
        if (!g_Thread)
        {
            g_Stop = false;
            g_Thread = new std::thread(Run);
        }
    }
    g_Wake.notify_one();
}

void NetThread::Wake()
{
    {
        std::lock_guard<std::mutex> lock(g_Mutex);
        g_Woken = true;
    }
    g_Wake.notify_one();
}

void NetThread::Shutdown()
{
    {
        std::lock_guard<std::mutex> lock(g_Mutex);
        if (!g_Thread)
            return;
        g_Stop = true;
    }
    g_Wake.notify_one();
    g_Thread->join();
    delete g_Thread;
    g_Thread = nullptr;
}
