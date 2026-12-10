#include "diagnostics.h"
#include <QtTest>
#include <QTemporaryDir>
#include <QFile>
#include <QFileInfo>
class DiagnosticTests:public QObject {
 Q_OBJECT
private slots:
 void rotationAndExport(){QTemporaryDir d;QString error;{
    hdr::Diagnostics log(d.path());for(int i=0;i<400;++i)hdr::Diagnostics::record(QString::number(i)+QString(8000,'x'));
    hdr::Diagnostics::record("LAST /测试素材/sky.HDR");qWarning("CAPTURED_WARNING");
    QVERIFY(QFileInfo(d.filePath("logs/session.log")).size()<=1024*1024);
    QVERIFY(QFileInfo(d.filePath("logs/session.log.1")).size()<=1024*1024);
    QVERIFY(hdr::Diagnostics::exportReport(d.filePath("report.txt"),&error));QFile f(d.filePath("report.txt"));QVERIFY(f.open(QIODevice::ReadOnly));const auto report=f.readAll();QVERIFY(report.contains("LAST"));QVERIFY(report.contains("CAPTURED_WARNING"));QVERIFY(report.contains("sky.HDR"));QVERIFY(report.size()<2100000);
    QVERIFY(!hdr::Diagnostics::exportReport(d.filePath("missing/report.txt"),&error));QVERIFY(!error.isEmpty());
    QVERIFY(!hdr::Diagnostics::exportReport(d.filePath("logs/session.log"),&error));
 }QVERIFY(!hdr::Diagnostics::exportReport(d.filePath("after.txt"),&error));}
};
QTEST_GUILESS_MAIN(DiagnosticTests)
#include "test_diagnostics.moc"
