#include "gallery.h"
#include <QApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTextStream>

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    constexpr int count=10000,cycles=50,trials=5;
    QTemporaryDir temporary;
    if(!temporary.isValid())return 1;
    hdr::DecodeService decoder(temporary.filePath("cache"));
    hdr::GalleryModel model(decoder);
    hdr::GalleryFilter filter;
    hdr::Entries entries;
    entries.reserve(count);
    for(int i=0;i<count;++i) {
        hdr::Entry entry;
        entry.path=QString("/synthetic/item_%1.exr").arg(count-i-1,5,10,QChar('0'));
        entry.version="fixture";entry.format="exr";entry.status="ready";
        entry.width=4096;entry.height=2048;entry.channels=3;entry.size=i+1;
        entries<<entry;
    }
    model.setEntries(entries);filter.setSourceModel(&model);
    const auto applyFilters=[&] {
        // Match GalleryWindow::State::applyFilters, including unchanged arguments.
        filter.setSort(hdr::GalleryFilter::Name,Qt::AscendingOrder);
        filter.setRecent({},false);
        filter.setFilters({},{},{},0,false,0);
    };
    applyFilters();
    const auto valid=[&] {
        if(model.rowCount()!=count||filter.rowCount()!=count)return false;
        for(int row=0;row<count;++row) {
            const auto source=filter.mapToSource(filter.index(row,0));
            if(!source.isValid()||model.entry(source.row()).path!=
                QString("/synthetic/item_%1.exr").arg(row,5,10,QChar('0')))return false;
        }
        return true;
    };
    if(!valid())return 2;
    QJsonObject warmup;
    QJsonArray samples;
    for(int round=0;round<=trials;++round) {
        qint64 modelNs=0,filtersNs=0;
        for(int cycle=0;cycle<cycles;++cycle) {
            const int changed=(round*cycles+cycle)%count;
            ++entries[changed].width;
            QElapsedTimer timer;timer.start();
            model.setEntries(entries);
            const int modelRows=filter.rowCount();
            modelNs+=timer.nsecsElapsed();
            timer.restart();
            applyFilters();
            const int filteredRows=filter.rowCount();
            filtersNs+=timer.nsecsElapsed();
            if(modelRows!=count||filteredRows!=count||model.entry(changed).width!=entries[changed].width)return 3;
        }
        if(!valid())return 4;
        const QJsonObject sample{{"model_update_total_ms",modelNs/1e6},{"model_update_mean_ms",modelNs/1e6/cycles},
                                 {"filters_total_ms",filtersNs/1e6},{"filters_mean_ms",filtersNs/1e6/cycles}};
        if(round==0)warmup=sample;else samples.append(sample);
    }
    const QJsonObject report{{"benchmark","gallery_repeated_filters"},{"qt_version",qVersion()},
                             {"platform",QApplication::platformName()},{"entries",count},{"cycles_per_round",cycles},
                             {"warmup_rounds",1},{"measured_rounds",trials},{"warmup",warmup},{"samples",samples},
                             {"validated",true}};
    QTextStream(stdout)<<QJsonDocument(report).toJson(QJsonDocument::Indented);
    return 0;
}
