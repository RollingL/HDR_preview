#include "single_instance.h"
#include <QtTest>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <QSysInfo>
#include <vector>
using namespace hdr;
namespace {
void printLine(const QString &value) { QTextStream stream(stdout);stream<<value<<'\n';stream.flush(); }
QStringList helperArguments(const QString &directory,int holdMs=10000) { return {"--instance-helper",directory,QString::number(holdMs)}; }
QByteArray awaitRole(QProcess &process) {
    QByteArray output; QElapsedTimer timer;timer.start();
    while(timer.elapsed()<5000) {
        output+=process.readAllStandardOutput();
        if(output.contains("PRIMARY")||output.contains("SECONDARY")||output.contains("ERROR"))break;
        if(process.state()==QProcess::NotRunning)break;
        process.waitForReadyRead(100);
    }
    return output;
}
}
class SingleInstanceTests final: public QObject {
    Q_OBJECT
private slots:
    void activationAndOrderlyRestart() {
        QTemporaryDir temporary; QVERIFY(temporary.isValid());
        {
            SingleInstance primary; QCOMPARE(primary.start(temporary.path()),SingleInstance::Result::Primary);
            QSignalSpy activation(&primary,&SingleInstance::activationRequested);
            QProcess secondary;secondary.start(QCoreApplication::applicationFilePath(),helperArguments(temporary.path()));
            QTRY_COMPARE_WITH_TIMEOUT(secondary.state(),QProcess::NotRunning,5000); const auto output=secondary.readAllStandardOutput()+secondary.readAllStandardError(); QVERIFY2(secondary.exitCode()==0,output.constData()); QVERIFY(output.contains("SECONDARY"));
            QTRY_COMPARE(activation.size(),1); QCOMPARE(primary.start(temporary.path()),SingleInstance::Result::Primary);
        }
        SingleInstance next; QCOMPARE(next.start(temporary.path()),SingleInstance::Result::Primary);
    }
    void simultaneousProcessesHaveOneOwner() {
        QTemporaryDir temporary; QVERIFY(temporary.isValid());std::vector<std::unique_ptr<QProcess>> processes;
        for(int i=0;i<5;++i){auto p=std::make_unique<QProcess>();p->start(QCoreApplication::applicationFilePath(),helperArguments(temporary.path()));processes.push_back(std::move(p));}
        int primaryCount=0,secondaryCount=0;bool errors=false;
        for(auto &process:processes){const auto output=awaitRole(*process);primaryCount+=output.contains("PRIMARY");secondaryCount+=output.contains("SECONDARY");errors|=output.contains("ERROR")||output.isEmpty();}
        for(auto &process:processes)if(process->state()!=QProcess::NotRunning){process->kill();process->waitForFinished(5000);}
        QCOMPARE(primaryCount,1);QCOMPARE(secondaryCount,4);QVERIFY(!errors);
    }
    void recoversAfterCrashAndOrderlyChildExit() {
        QTemporaryDir temporary;QVERIFY(temporary.isValid());
        QProcess first;first.start(QCoreApplication::applicationFilePath(),helperArguments(temporary.path()));
        const auto role=awaitRole(first);if(!role.contains("PRIMARY")){first.kill();first.waitForFinished(5000);}QVERIFY(role.contains("PRIMARY"));
        first.kill();QVERIFY(first.waitForFinished(5000));
        QProcess recovered;recovered.start(QCoreApplication::applicationFilePath(),helperArguments(temporary.path(),150));
        QVERIFY(recovered.waitForFinished(5000));QCOMPARE(recovered.exitCode(),0);QVERIFY(recovered.readAllStandardOutput().contains("PRIMARY"));
        SingleInstance after;QCOMPARE(after.start(temporary.path()),SingleInstance::Result::Primary);
    }
    void oldLiveLockIsNeverStolen() {
        QTemporaryDir temporary;QVERIFY(temporary.isValid());
        const auto path=temporary.filePath(".hdrshelf-instance.lock");QLockFile existing(path);existing.setStaleLockTime(0);QVERIFY(existing.tryLock(0));
        // Create an old lock record with this live owner's identity. Windows holds
        // real QLockFile handles exclusively, so their timestamp cannot be edited.
        qint64 pid=0;QString host,name;QVERIFY(existing.getLockInfo(&pid,&host,&name));existing.unlock();
        QFile stamp(path);QVERIFY(stamp.open(QIODevice::ReadWrite));
        const auto record=QByteArray::number(pid)+'\n'+name.toUtf8()+'\n'+host.toUtf8()+'\n'+QSysInfo::machineUniqueId()+'\n'+QSysInfo::bootUniqueId()+'\n';
        QCOMPARE(stamp.write(record),record.size());QVERIFY(stamp.flush());QVERIFY(stamp.setFileTime(QDateTime::currentDateTime().addDays(-100),QFileDevice::FileModificationTime));stamp.close();
        QProcess other;other.start(QCoreApplication::applicationFilePath(),helperArguments(temporary.path()));
        QVERIFY(other.waitForFinished(5000));QCOMPARE(other.exitCode(),3);QVERIFY(other.readAllStandardOutput().contains("ERROR"));QVERIFY(QFileInfo::exists(path));
        QVERIFY(QFile::remove(path));SingleInstance next;QCOMPARE(next.start(temporary.path()),SingleInstance::Result::Primary);
    }
    void invalidDirectoryFailsClosed() {
        QTemporaryDir temporary;QFile file(temporary.filePath("ordinary-file"));QVERIFY(file.open(QIODevice::WriteOnly));file.close();
        SingleInstance instance;QCOMPARE(instance.start(file.fileName()),SingleInstance::Result::Error);QVERIFY(!instance.error().isEmpty());
        QCOMPARE(instance.start(QString()),SingleInstance::Result::Error);
    }
};
int main(int argc,char **argv) {
    QCoreApplication application(argc,argv);const auto args=application.arguments();
    if(args.size()==4&&args[1]=="--instance-helper") {
        SingleInstance instance;QObject::connect(&instance,&SingleInstance::activationRequested,&application,[]{printLine("ACTIVATED");});
        const auto result=instance.start(args[2]);
        if(result==SingleInstance::Result::AlreadyRunning){printLine("SECONDARY");return 0;}
        if(result==SingleInstance::Result::Error){printLine("ERROR: "+instance.error());return 3;}
        printLine("PRIMARY");QTimer::singleShot(args[3].toInt(),&application,&QCoreApplication::quit);return application.exec();
    }
    SingleInstanceTests tests;return QTest::qExec(&tests,argc,argv);
}
#include "test_single_instance.moc"
