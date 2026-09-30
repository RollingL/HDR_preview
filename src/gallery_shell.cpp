#include "gallery_shell.h"
#include "ui_tokens.h"
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QSplitter>
#include <QGridLayout>
#include <QResizeEvent>
namespace hdr {
QSize SearchField::sizeHint()const{return {ui::SearchWidth,ui::SearchHeight};}
FlowLayout::FlowLayout(QWidget *p):QLayout(p){setContentsMargins(0,0,0,0);setSpacing(8);}
FlowLayout::~FlowLayout(){while(auto *item=takeAt(0))delete item;}
void FlowLayout::addItem(QLayoutItem *item){items_<<item;}
int FlowLayout::count()const{return items_.size();}
QLayoutItem *FlowLayout::itemAt(int i)const{return items_.value(i);}
QLayoutItem *FlowLayout::takeAt(int i){return i>=0&&i<items_.size()?items_.takeAt(i):nullptr;}
QSize FlowLayout::minimumSize()const{QSize s;for(auto *i:items_)if(!i->isEmpty())s=s.expandedTo(i->minimumSize());return s;}
QSize FlowLayout::sizeHint()const{QSize s(0,0);for(auto *i:items_)if(!i->isEmpty()){s.setWidth(s.width()+i->sizeHint().width()+spacing());s.setHeight(qMax(s.height(),i->sizeHint().height()));}s.rwidth()=qMax(0,s.width()-spacing());return s;}
int FlowLayout::heightForWidth(int w)const{return arrange(QRect(0,0,w,0),true);}
void FlowLayout::setGeometry(const QRect &r){QLayout::setGeometry(r);arrange(r,false);}
int FlowLayout::arrange(const QRect &r,bool test)const{
    int x=r.x(),y=r.y(),line=0;
    for(auto *item:items_){if(item->isEmpty())continue;auto size=item->sizeHint();
        if(x>r.x()&&x+size.width()>r.right()+1){x=r.x();y+=line+spacing();line=0;}
        size.setWidth(qMin(size.width(),r.width()));
        if(item->hasHeightForWidth())size.setHeight(item->heightForWidth(size.width()));
        if(!test)item->setGeometry(QRect(QPoint(x,y),size));
        x+=size.width()+spacing();line=qMax(line,size.height());
    }return y+line-r.y();
}
SummaryRow::SummaryRow(QWidget *leading,QWidget *actions,QWidget *parent):QWidget(parent),leading_(leading),actions_(actions){
    setObjectName("summaryRow");grid_=new QGridLayout(this);grid_->setContentsMargins(0,0,0,0);grid_->setSpacing(8);
    grid_->setColumnStretch(0,1);grid_->addWidget(leading_,0,0);grid_->addWidget(actions_,0,1,Qt::AlignRight);
}
void SummaryRow::resizeEvent(QResizeEvent *event){
    QWidget::resizeEvent(event);updateWrap();
}
bool SummaryRow::event(QEvent *event){
    // Count text can grow after a scan even when the window width is unchanged.
    if(event->type()==QEvent::LayoutRequest)updateWrap();
    return QWidget::event(event);
}
void SummaryRow::updateWrap(){
    actions_->setMaximumWidth(width());
    const bool wrap=width()<leading_->sizeHint().width()+actions_->sizeHint().width()+16;
    if(wrap!=wrapped_){wrapped_=wrap;grid_->removeWidget(actions_);if(wrap)grid_->addWidget(actions_,1,0,1,2,Qt::AlignRight);else grid_->addWidget(actions_,0,1,Qt::AlignRight);}
}
GalleryShell::GalleryShell(QWidget *p):QWidget(p){
    auto *root=new QHBoxLayout(this);root->setContentsMargins(0,0,0,0);root->setSpacing(0);
    outer=new QSplitter(this);outer->setObjectName("navigationSplitter");outer->setChildrenCollapsible(false);root->addWidget(outer);
    sidebar=new QWidget;sidebar->setObjectName("sidebar");sidebar->setMinimumWidth(190);sidebar->setMaximumWidth(360);
    navigation=new QVBoxLayout(sidebar);navigation->setContentsMargins(14,44,14,16);navigation->setSpacing(8);outer->addWidget(sidebar);
    auto *right=new QWidget;auto *rightLayout=new QVBoxLayout(right);rightLayout->setContentsMargins(0,0,0,0);rightLayout->setSpacing(0);outer->addWidget(right);
    topBar=new QWidget;topBar->setObjectName("topBar");header=new QHBoxLayout(topBar);header->setContentsMargins(30,26,24,26);header->setSpacing(12);rightLayout->addWidget(topBar);
    body=new QSplitter;body->setObjectName("contentSplitter");body->setChildrenCollapsible(false);rightLayout->addWidget(body,1);
    workspace=new QWidget;workspace->setObjectName("workspace");workspace->setMinimumWidth(340);content=new QVBoxLayout(workspace);content->setContentsMargins(24,8,8,12);content->setSpacing(10);body->addWidget(workspace);
    auto flow=[&]{auto *host=new QWidget;auto *layout=new FlowLayout(host);content->addWidget(host);return layout;};tools=flow();filters=flow();tools->parentWidget()->setObjectName("primaryToolbar");filters->parentWidget()->setObjectName("filterToolbar");tools->setSpacing(12);filters->setSpacing(16);
    inspectorHost=new QWidget;inspectorHost->setObjectName("inspector");inspectorHost->setMinimumWidth(260);inspectorHost->setMaximumWidth(540);inspector=new QVBoxLayout(inspectorHost);inspector->setContentsMargins(0,0,0,0);body->addWidget(inspectorHost);
    outer->setStretchFactor(0,0);outer->setStretchFactor(1,1);outer->setSizes({ui::SidebarWidth,1380});body->setStretchFactor(0,1);body->setStretchFactor(1,0);body->setSizes({912,ui::InspectorWidth});
}
}
