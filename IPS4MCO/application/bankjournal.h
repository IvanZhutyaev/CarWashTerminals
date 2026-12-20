#pragma once
#include <QString>

// Neither PilotNT nor the PLC register protocol exposes an idempotent replay operation.
class BankJournal
{
  public:
    enum class State { Approved, Delivered, Declined, Review };
    virtual ~BankJournal() = default;
    virtual QString startSale(quint16 kopecks) = 0;
    virtual bool recordSale(const QString &key, State state) = 0;
    virtual int unresolvedSales() = 0;
};
