#pragma once

#include <QThread>
#include <QMap>

class SyncWorker final : public QThread
{
    Q_OBJECT
  public:
    SyncWorker(const QString &directory, const QMap<QString, QString> &settings)
        : directory(directory), settings(settings)
    {
    }
    ~SyncWorker() override
    {
        requestInterruption();
        wait();
    }

  signals:
    void synchronized(bool success);

  private:
    void run() override;
    const QString directory;
    const QMap<QString, QString> settings;
};
