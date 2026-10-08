#include "gallery_shell.h"
#include "ui_tokens.h"
#include "ui_icons.h"
#include <QPainter>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QSplitter>

namespace hdr {
SearchField::SearchField(QWidget *parent):QLineEdit(parent){setTextMargins(30,0,0,0);}
QSize SearchField::sizeHint()const{return {ui::SearchWidth,ui::SearchHeight};}
void SearchField::paintEvent(QPaintEvent *event){
    QLineEdit::paintEvent(event);
    QPainter painter(this);
    // This is not a QToolButton: global button min-height/padding cannot move it.
    const int extent=ui::IconSize;
    ui::icon(u"search",palette().color(QPalette::PlaceholderText),extent).paint(&painter,QRect(14,(height()-extent)/2,extent,extent));
}
FlowLayout::FlowLayout(QWidget *p):QLayout(p){setContentsMargins(0,0,0,0);setSpacing(8);}
FlowLayout::~FlowLayout(){while(auto *item=takeAt(0))delete item;}
void FlowLayout::addItem(QLayoutItem *item){items_<<item;invalidate();}
int FlowLayout::count()const{return items_.size();}
QLayoutItem *FlowLayout::itemAt(int i)const{return items_.value(i);}
QLayoutItem *FlowLayout::takeAt(int i){if(i<0||i>=items_.size())return nullptr;auto *item=items_.takeAt(i);invalidate();return item;}
QSize FlowLayout::minimumSize()const{QSize s(0,0);for(auto *i:items_)if(!i->isEmpty())s=s.expandedTo(i->minimumSize());return s;}
QSize FlowLayout::sizeHint()const{QSize s(0,0);for(auto *i:items_)if(!i->isEmpty()){s.setWidth(s.width()+i->sizeHint().width()+spacing());s.setHeight(qMax(s.height(),i->sizeHint().height()));}s.rwidth()=qMax(0,s.width()-spacing());return s;}
int FlowLayout::heightForWidth(int w)const{return arrange(QRect(0,0,w,0),true);}
void FlowLayout::setGeometry(const QRect &r){QLayout::setGeometry(r);arrange(r,false);}
int FlowLayout::arrange(const QRect &r,bool test)const{
    if(r.width()<=0)return 0;
    int x=r.x(),y=r.y(),line=0;
    for(auto *item:items_){if(item->isEmpty())continue;auto size=item->sizeHint();
        if(x>r.x()&&x+size.width()>r.right()+1){x=r.x();y+=line+spacing();line=0;}
        size.setWidth(qMin(size.width(),r.width()));
        if(item->hasHeightForWidth()){const int height=item->heightForWidth(size.width());if(height>=0)size.setHeight(height);}
        const QRect target(QPoint(x,y),size);
        if(!test&&item->geometry()!=target)item->setGeometry(target);
        x+=size.width()+spacing();line=qMax(line,size.height());
    }return y+line-r.y();
}
namespace {
// A stable two-part row. Width-dependent geometry is calculated without changing
// widget constraints or moving items between grid cells during layout activation.
class SummaryLayout final : public QLayout {
public:
    explicit SummaryLayout(QWidget *parent):QLayout(parent){setContentsMargins(0,0,0,0);setSpacing(8);}
    ~SummaryLayout()override{while(auto *item=takeAt(0))delete item;}
    void addItem(QLayoutItem *item)override{items_<<item;invalidate();}
    int count()const override{return items_.size();}
    QLayoutItem *itemAt(int i)const override{return items_.value(i);}
    QLayoutItem *takeAt(int i)override{if(i<0||i>=items_.size())return nullptr;auto *item=items_.takeAt(i);invalidate();return item;}
    bool hasHeightForWidth()const override{return true;}
    Qt::Orientations expandingDirections()const override{return Qt::Horizontal;}
    QSize minimumSize()const override{QSize size(0,0);for(auto *item:items_)size=size.expandedTo(item->minimumSize());return size;}
    QSize sizeHint()const override{if(items_.size()!=2)return minimumSize();const auto a=items_[0]->sizeHint(),b=items_[1]->sizeHint();return {a.width()+b.width()+spacing(),qMax(a.height(),b.height())};}
    int heightForWidth(int width)const override{return arrange(QRect(0,0,qMax(0,width),0),false);}
    void setGeometry(const QRect &rect)override{QLayout::setGeometry(rect);arrange(rect,true);}
private:
    QList<QLayoutItem*> items_;
    int arrange(const QRect &rect,bool apply)const{
        if(items_.size()!=2||rect.width()<=0)return 0;
        auto *leading=items_[0],*actions=items_[1];const QSize left=leading->sizeHint(),right=actions->sizeHint();
        const bool wrap=rect.width()<left.width()+right.width()+spacing();
        const int actionWidth=qMin(rect.width(),right.width());
        const int leftWidth=wrap?rect.width():qMax(0,rect.width()-actionWidth-spacing());
        auto height=[](QLayoutItem *item,int width){const int h=item->hasHeightForWidth()?item->heightForWidth(width):-1;return h>=0?h:item->sizeHint().height();};
        const int leftHeight=height(leading,leftWidth),rightHeight=height(actions,actionWidth);
        const int total=wrap?leftHeight+spacing()+rightHeight:qMax(leftHeight,rightHeight);
        if(apply){
            const int top=rect.y()+qMax(0,(rect.height()-total)/2);
            const QRect a(rect.x(),top+(wrap?0:(total-leftHeight)/2),leftWidth,leftHeight);
            const QRect b(rect.right()-actionWidth+1,top+(wrap?leftHeight+spacing():(total-rightHeight)/2),actionWidth,rightHeight);
            if(leading->geometry()!=a)leading->setGeometry(a);
            if(actions->geometry()!=b)actions->setGeometry(b);
        }
        return total;
    }
};
}
SummaryRow::SummaryRow(QWidget *leading,QWidget *actions,QWidget *parent):QWidget(parent){
    setObjectName("summaryRow");auto *layout=new SummaryLayout(this);layout->addWidget(leading);layout->addWidget(actions);
}
GalleryShell::GalleryShell(QWidget *p):QWidget(p){
    auto *root=new QHBoxLayout(this);root->setContentsMargins(0,0,0,0);root->setSpacing(0);
    outer=new QSplitter(this);outer->setObjectName("navigationSplitter");outer->setChildrenCollapsible(false);root->addWidget(outer);
    sidebar=new QWidget;sidebar->setObjectName("sidebar");sidebar->setMinimumWidth(190);sidebar->setMaximumWidth(360);
    navigation=new QVBoxLayout(sidebar);navigation->setContentsMargins(14,44,14,16);navigation->setSpacing(8);outer->addWidget(sidebar);
    auto *right=new QWidget;auto *rightLayout=new QVBoxLayout(right);rightLayout->setContentsMargins(0,0,0,0);rightLayout->setSpacing(0);outer->addWidget(right);
    topBar=new QWidget;topBar->setObjectName("topBar");header=new QHBoxLayout(topBar);header->setContentsMargins(30,26,24,26);header->setSpacing(12);header->setAlignment(Qt::AlignVCenter);rightLayout->addWidget(topBar);
    body=new QSplitter;body->setObjectName("contentSplitter");body->setChildrenCollapsible(false);rightLayout->addWidget(body,1);
    workspace=new QWidget;workspace->setObjectName("workspace");workspace->setMinimumWidth(340);content=new QVBoxLayout(workspace);content->setContentsMargins(24,8,8,12);content->setSpacing(10);body->addWidget(workspace);
    auto flow=[&]{auto *host=new QWidget;auto *layout=new FlowLayout(host);content->addWidget(host);return layout;};tools=flow();filters=flow();tools->parentWidget()->setObjectName("primaryToolbar");filters->parentWidget()->setObjectName("filterToolbar");tools->setSpacing(12);filters->setSpacing(16);
    inspectorHost=new QWidget;inspectorHost->setObjectName("inspector");inspectorHost->setMinimumWidth(260);inspectorHost->setMaximumWidth(540);inspector=new QVBoxLayout(inspectorHost);inspector->setContentsMargins(0,0,0,0);body->addWidget(inspectorHost);
    outer->setStretchFactor(0,0);outer->setStretchFactor(1,1);outer->setSizes({ui::SidebarWidth,1380});body->setStretchFactor(0,1);body->setStretchFactor(1,0);body->setSizes({912,ui::InspectorWidth});
}
}
