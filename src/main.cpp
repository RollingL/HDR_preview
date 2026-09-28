#include "worker.h"
#include "decode.h"
#include "catalog.h"
#include <QApplication>
#include <QCoreApplication>
#include <QMainWindow>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QSlider>
#include <QFileDialog>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QDateTime>
#include <QFileInfo>
#include <QMessageBox>
#include <QScrollArea>
int main(int argc,char **argv) {
    if(argc==4 && QString::fromLocal8Bit(argv[1])=="--decode") {
        QCoreApplication app(argc,argv);
        return hdr::runWorker(QString::fromLocal8Bit(argv[2]),QString::fromLocal8Bit(argv[3]));
    }
    QApplication app(argc,argv);
    app.setOrganizationName("HDRShelf"); app.setApplicationName("HDRShelf"); app.setApplicationVersion("0.1.0");
    qRegisterMetaType<hdr::Entries>(); qRegisterMetaType<hdr::DecodeResult>();
    QTemporaryDir smokeDir;
    const bool smoke=app.arguments().contains("--smoke-test");
    auto data=smoke?smokeDir.path():QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    hdr::Catalog catalog(data); if(!catalog.open()) { if(smoke) qCritical().noquote()<<catalog.error(); else QMessageBox::critical(nullptr,"索引无法打开",catalog.error()); return 1; }
    hdr::DecodeService decoder(data+"/thumbnails");
    QMainWindow window; window.setWindowTitle("HDR Shelf · Phase 1 风险原型"); window.resize(1100,760);
    auto central=new QWidget; auto layout=new QVBoxLayout(central);
    auto title=new QLabel("HDR Shelf   /   HDR 素材预览"); title->setStyleSheet("font-size:24px;font-weight:600;padding:16px"); layout->addWidget(title);
    auto open=new QPushButton("打开 HDR / EXR 样本"); layout->addWidget(open);
    auto info=new QLabel("Phase 1：验证本机图像解码、普通屏幕显示和独立进程恢复。"); info->setWordWrap(true); layout->addWidget(info);
    auto scroll=new QScrollArea; auto image=new QLabel; image->setAlignment(Qt::AlignCenter); scroll->setWidget(image); scroll->setWidgetResizable(true); layout->addWidget(scroll,1);
    auto exposure=new QSlider(Qt::Horizontal); exposure->setRange(-100,100); layout->addWidget(new QLabel("曝光 −10 EV 至 +10 EV")); layout->addWidget(exposure);
    window.setCentralWidget(central);
    std::shared_ptr<hdr::FloatImage> current;
    auto update=[&]{if(current) image->setPixmap(QPixmap::fromImage(hdr::toneMap(*current,exposure->value()/10.,true)));};
    QObject::connect(exposure,&QSlider::valueChanged,&window,update);
    QObject::connect(open,&QPushButton::clicked,&window,[&]{
        auto path=QFileDialog::getOpenFileName(&window,"打开样本",{},"HDR / EXR (*.hdr *.HDR *.exr *.EXR)"); if(path.isEmpty()) return;
        hdr::Entry e; e.path=hdr::normalizedPath(path); e.version=hdr::fileVersion(e.path); info->setText("正在独立进程解码…"); decoder.request(e,true);
    });
    QObject::connect(&decoder,&hdr::DecodeService::ready,&window,[&](const hdr::DecodeResult &r){
        if(!r.error.isEmpty()) {info->setText(r.code+"："+r.error);return;}
        current=r.image; exposure->setValue(0);update();
        info->setText(QString("%1 × %2 · %3\n%4").arg(r.metadata["width"].toInt()).arg(r.metadata["height"].toInt()).arg(r.metadata["color"].toString(),r.path));
    });
    window.show();
    if(smoke) QTimer::singleShot(250,&app,&QCoreApplication::quit);
    return app.exec();
}
