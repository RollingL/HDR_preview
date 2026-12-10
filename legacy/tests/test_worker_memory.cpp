// Exercise the worker's actual private limit setup without adding a production API.
#include "../src/worker.cpp"
#include <QDebug>

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    if(app.arguments().size()==2) {
        const bool full=app.arguments()[1]=="full";
        hdr::applyMemoryLimit(full);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        if(!QueryInformationJobObject(nullptr,JobObjectExtendedLimitInformation,&info,sizeof(info),nullptr)) {
            qCritical()<<"Cannot query decoder job:"<<GetLastError();return 1;
        }
        const SIZE_T expected=(full?16ULL:2ULL)*1024*1024*1024;
        if(!(info.BasicLimitInformation.LimitFlags&JOB_OBJECT_LIMIT_PROCESS_MEMORY)||info.ProcessMemoryLimit!=expected) {
            qCritical()<<"Wrong process memory limit:"<<info.ProcessMemoryLimit;return 2;
        }
        void *small=VirtualAlloc(nullptr,65536,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
        if(!small)return 3;
        VirtualFree(small,0,MEM_RELEASE);
        if(!full) {
            void *excess=VirtualAlloc(nullptr,expected+65536,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(excess){VirtualFree(excess,0,MEM_RELEASE);qCritical()<<"Allocation exceeded the decoder budget";return 4;}
        }
        qInfo()<<"Decoder job memory limit verified:"<<expected<<"bytes";
        return 0;
    }
    for(const auto &mode:{QString("thumbnail"),QString("full")}) {
        QProcess child;
        child.start(app.applicationFilePath(),{mode});
        if(!child.waitForFinished(15000)){child.kill();child.waitForFinished();return 5;}
        qInfo().noquote()<<child.readAllStandardError();
        if(child.exitStatus()!=QProcess::NormalExit||child.exitCode()!=0)return 6;
    }
    return 0;
}
