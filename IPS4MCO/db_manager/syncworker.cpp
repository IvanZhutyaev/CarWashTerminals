#include "syncworker.h"
#include "sqlaccountrepository.h"

void SyncWorker::run()
{
    // Both connections are created and released on their owning thread.
    SqlAccountRepository worker(directory, settings);
    emit synchronized(worker.synchronize());
}
