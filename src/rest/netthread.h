#pragma once
// The one thread that does all network I/O (REST and WebSocket) on a single
// curl multi handle, so no transfer waits for another or for the game.
// Only this thread may perform, send, receive or clean up a transfer: Sven
// Co-op's Linux libcurl corrupts memory when two threads do that at once.
// Tasks must not call into AngelScript or the engine.
#include <memory>
#include "curlfn.h"

class NetTask
{
public:
    virtual ~NetTask() = default;

    // All of these run on the network thread. A handle added to the multi
    // handle must have CURLOPT_PRIVATE set to the NetTask* that owns it.
    virtual bool Start(CURLM* multi) = 0;              // false: already finished
    virtual void Done(CURLM* multi, CURLcode code) = 0; // its transfer completed
    virtual bool Tick(CURLM* multi) = 0;               // false: finished, drop it
    virtual void Cancel(CURLM* multi) = 0;             // the plugin is unloading
};

namespace NetThread
{
    void Submit(std::shared_ptr<NetTask> task); // starts the thread when needed
    void Wake();                                // there is something to send or stop
    void Shutdown();                            // cancels every task and joins
}
