#pragma once
#include <QString>
#include <QtLogging>
namespace hdr {
// One process-wide bounded log. Only the primary GUI installs the handler.
class Diagnostics final {
public:
    explicit Diagnostics(const QString &directory);
    ~Diagnostics();
    Diagnostics(const Diagnostics&)=delete;
    Diagnostics &operator=(const Diagnostics&)=delete;
    static void record(const QString &message);
    static bool exportReport(const QString &destination,QString *error=nullptr);
private:
    QtMessageHandler previous_=nullptr;
    static void message(QtMsgType,const QMessageLogContext&,const QString&);
};
}
