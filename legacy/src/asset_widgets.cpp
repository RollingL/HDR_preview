#include "asset_widgets.h"
#include "gallery.h"
#include "ui_icons.h"
#include "ui_tokens.h"
#include <QDateTime>
#include <QFileInfo>
#include <QFontMetrics>
#include <QGridLayout>
#include <QLabel>
#include <QListView>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QTextEdit>
#include <QTextDocument>
#include <QTextCursor>
#include <QTextBlockFormat>
#include <QSignalBlocker>
#include <QAbstractTextDocumentLayout>
#include <QEvent>
#include <cmath>
#include <memory>
#include <QToolButton>
#include <QVBoxLayout>

namespace hdr {
namespace {
constexpr int cardInset=8, cardRadius=10, mediaRadius=7, metadataHeight=96;
constexpr int inspectorPadding=24, inspectorTop=64, propertyLabelWidth=124, propertyRowHeight=36;
QString stateText(const Entry &e) {
    if(e.status=="ready")return QStringLiteral("就绪");
    if(e.status=="pending")return QStringLiteral("等待读取");
    if(e.status=="offline")return QStringLiteral("位置不可用");
    if(e.status=="missing")return QStringLiteral("文件丢失 · 请检查路径");
    return QStringLiteral("读取异常");
}
QString dimensions(const Entry &e) {return e.width>0?QString("%1 × %2").arg(e.width).arg(e.height):QStringLiteral("分辨率待识别");}
void cover(QPainter &p,const QRect &target,const QPixmap &pixmap) {
    if(pixmap.isNull()||target.isEmpty())return;
    QSizeF source=pixmap.size(); source.scale(target.size(),Qt::KeepAspectRatioByExpanding);
    const double ratio=source.width()/pixmap.width();
    const QSizeF crop(target.width()/ratio,target.height()/ratio);
    const QRectF sourceRect((pixmap.width()-crop.width())/2,(pixmap.height()-crop.height())/2,crop.width(),crop.height());
    p.drawPixmap(QRectF(target),pixmap,sourceRect);
}
void drawIcon(QPainter &p,const QString &name,const QRect &rect,const QColor &color={}) {ui::icon(name,color.isValid()?color:QColor(ui::TextSecondary),rect.width()).paint(&p,rect);}
class Thumbnail final : public QWidget {
public:
    QPixmap image;
    QString placeholder=QStringLiteral("选择素材查看预览");
    explicit Thumbnail(QWidget *parent):QWidget(parent){setMinimumHeight(120);setMaximumHeight(280);QSizePolicy policy(QSizePolicy::Expanding,QSizePolicy::Preferred);policy.setHeightForWidth(true);setSizePolicy(policy);}
    bool hasHeightForWidth()const override{return true;}
    int heightForWidth(int w)const override{return qBound(120,w/2,280);}
    QSize sizeHint()const override{return {340,170};}
    QSize minimumSizeHint()const override{return {0,120};}
    void paintEvent(QPaintEvent *)override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);QPainterPath clip;clip.addRoundedRect(rect(),mediaRadius,mediaRadius);p.setClipPath(clip);p.fillRect(rect(),QColor(ui::RaisedBackground));
        if(!image.isNull()){QSize fitted=image.size();fitted.scale(size(),Qt::KeepAspectRatio);QRect target(QPoint(),fitted);target.moveCenter(rect().center());p.setRenderHint(QPainter::SmoothPixmapTransform);p.drawPixmap(target,image);}
        else {drawIcon(p,QStringLiteral("image"),QRect(width()/2-16,height()/2-32,32,32));p.setPen(QColor(ui::TextSecondary));p.drawText(rect().adjusted(12,38,-12,0),Qt::AlignCenter|Qt::TextWordWrap,placeholder);}
    }
};
// The stored text stays complete for tooltips, accessibility and copying.
class PathLabel final : public QLabel {
public:
    explicit PathLabel(QWidget *parent):QLabel(parent){
        setTextFormat(Qt::PlainText);setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        setMinimumWidth(0);setFixedHeight(propertyRowHeight);
    }
    void paintEvent(QPaintEvent *)override {
        QPainter painter(this);painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(rect(),Qt::AlignVCenter,fontMetrics().elidedText(text(),Qt::ElideMiddle,width()));
    }
};
class ContentTextEdit final : public QTextEdit {
public:
    explicit ContentTextEdit(QWidget *parent):QTextEdit(parent){
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        document()->setDocumentMargin(0);
        QSizePolicy policy(QSizePolicy::Expanding,QSizePolicy::Preferred);
        policy.setHeightForWidth(true);setSizePolicy(policy);
        connect(this,&QTextEdit::textChanged,this,[this]{updateGeometry();});
    }
    void setContent(const QString &text) {
        QSignalBlocker blocker(this);
        setPlainText(text);
        QTextCursor cursor(document());cursor.select(QTextCursor::Document);
        QTextBlockFormat format;format.setLineHeight(130,QTextBlockFormat::ProportionalHeight);
        cursor.mergeBlockFormat(format);
        blocker.unblock();
        emit textChanged(); // Preserve the existing one-notification details update contract.
    }
    bool hasHeightForWidth()const override{return true;}
    int heightForWidth(int width)const override {
        // Measure independently. Neither document layout nor resize callbacks
        // may change this widget's min/max height: that feeds back into the
        // enclosing scroll area's width and can oscillate during live resizing.
        // Clone the paragraph formatting too, so relaxed line spacing is part
        // of the measured height and the outer scroll area never clips text.
        const std::unique_ptr<QTextDocument> measurement(document()->clone());
        measurement->setTextWidth(qMax(1,width-2*frameWidth()-4));
        return qMax(fontMetrics().height()+4,int(std::ceil(measurement->size().height()))+2*frameWidth()+4);
    }
    QSize sizeHint()const override{return {240,heightForWidth(240)};}
    QSize minimumSizeHint()const override{return {0,fontMetrics().height()+4};}
};
// Paint theme-aware vectors rather than storing a pixmap in the old palette.
class MetadataGlyph final : public QWidget {
public:
    MetadataGlyph(const QString &name,QWidget *parent):QWidget(parent),name_(name){setFixedSize(17,17);}
    void paintEvent(QPaintEvent *)override {QPainter painter(this);drawIcon(painter,name_,rect());}
private:
    QString name_;
};
class ShrinkableLabel final : public QLabel {
public:
    using QLabel::QLabel;
    QSize minimumSizeHint()const override {QSize hint=QLabel::minimumSizeHint();hint.setWidth(0);return hint;}
};
QLabel *label(const QString &text,QWidget *parent,const char *name=nullptr,bool shrinkable=false) {
    QLabel *result=shrinkable?new ShrinkableLabel(text,parent):new QLabel(text,parent);if(name)result->setObjectName(name);result->setMinimumWidth(0);result->setTextFormat(Qt::PlainText);result->setTextInteractionFlags(Qt::TextSelectableByMouse);return result;
}
QToolButton *tool(QWidget *parent,const QString &name,const QString &tip) {
    auto *button=new QToolButton(parent);button->setIcon(ui::icon(name));button->setToolTip(tip);button->setAccessibleName(tip);button->setFixedSize(34,34);button->setIconSize({18,18});return button;
}
}
AssetDelegate::AssetDelegate(QListView *parent):QStyledItemDelegate(parent){}
QSize AssetDelegate::sizeHint(const QStyleOptionViewItem &,const QModelIndex &)const {
    const auto *view=qobject_cast<const QListView*>(parent());
    if(view&&view->viewMode()==QListView::ListMode)return {220,64};
    return view?view->gridSize()-QSize(14,8):QSize(230,230);
}
void AssetDelegate::paint(QPainter *p,const QStyleOptionViewItem &o,const QModelIndex &index)const {
    const auto *proxy=dynamic_cast<const GalleryFilter*>(index.model());if(!proxy)return;
    const auto *model=static_cast<const GalleryModel*>(proxy->sourceModel());const auto source=proxy->mapToSource(index);if(!source.isValid())return;
    const Entry &e=model->entry(source.row());const auto *view=qobject_cast<const QListView*>(parent());const bool list=view&&view->viewMode()==QListView::ListMode;
    const bool selected=o.state&QStyle::State_Selected,hover=o.state&QStyle::State_MouseOver;
    p->save();p->setRenderHint(QPainter::Antialiasing);p->setFont(o.font);
    const QRect frame=o.rect.adjusted(1,1,-1,-1);p->setPen(QPen(selected?QColor(ui::SelectedBorder):QColor(ui::CardBorderColor),selected?2:1));p->setBrush(QColor(hover?ui::CardHoverBackground:ui::CardBackground));p->drawRoundedRect(frame,cardRadius,cardRadius);
    const QRect imageRect=list?QRect(frame.left()+6,frame.top()+6,90,frame.height()-12):frame.adjusted(cardInset,cardInset,-cardInset,-metadataHeight);
    p->save();QPainterPath clip;clip.addRoundedRect(imageRect,mediaRadius,mediaRadius);p->setClipPath(clip);p->fillRect(imageRect,QColor(ui::Background));
    p->setRenderHint(QPainter::SmoothPixmapTransform);
    const auto thumbnail=index.data(Qt::DecorationRole).value<QPixmap>();
    if(!thumbnail.isNull())cover(*p,imageRect,thumbnail);
    else {drawIcon(*p,QStringLiteral("image"),QRect(imageRect.center()-QPoint(12,20),QSize(24,24)));if(!list){p->setPen(QColor(ui::TextSecondary));p->drawText(imageRect.adjusted(6,30,-6,0),Qt::AlignCenter|Qt::TextWordWrap,stateText(e));}}
    p->restore();
    if(!list){
        const QString fmt=e.format.toUpper();const int width=o.fontMetrics.horizontalAdvance(fmt)+12;QRect chip(imageRect.right()-width-4,imageRect.bottom()-23,width,21);p->setPen(Qt::NoPen);p->setBrush(QColor(13,19,27,210));p->drawRoundedRect(chip,4,4);p->setPen(QColor("#edf2f8"));p->drawText(chip,Qt::AlignCenter,fmt);
        QRect checkbox(imageRect.left()+6,imageRect.top()+6,16,16);p->setBrush(QColor(13,19,27,180));p->setPen(QPen(selected?QColor(ui::SelectedBorder):QColor("#edf2f8"),1.5));p->drawRoundedRect(checkbox,3,3);if(selected)drawIcon(*p,QStringLiteral("check"),checkbox.adjusted(1,1,-1,-1),QColor("#edf2f8"));
    }
    if(e.favorite)drawIcon(*p,QStringLiteral("star-filled"),QRect(imageRect.right()-26,imageRect.top()+5,22,22),QColor("#f9c74f"));
    const int left=list?imageRect.right()+12:frame.left()+9;
    QRect name(left,list?frame.top()+8:imageRect.bottom()+8,frame.right()-left-8,23);
    QFont title=o.font;title.setPixelSize(16);title.setWeight(QFont::Medium);p->setFont(title);p->setPen(QColor(ui::TextPrimary));p->drawText(name,Qt::AlignVCenter,QFontMetrics(title).elidedText(index.data().toString(),Qt::ElideMiddle,name.width()));
    QFont metadata=o.font;metadata.setPixelSize(14);p->setFont(metadata);const QFontMetrics metrics(metadata);p->setPen(QColor(ui::TextSecondary));QRect meta=name.translated(0,31);
    const QString info=dimensions(e)+QStringLiteral(" · ")+humanSize(e.size);p->drawText(meta,Qt::AlignVCenter,metrics.elidedText(info,Qt::ElideRight,meta.width()));
    if(!list){QRect date=meta.translated(0,30);drawIcon(*p,QStringLiteral("clock"),QRect(date.left(),date.top()+4,14,14));date.adjust(21,0,0,0);const QString text=e.status=="ready"?QDateTime::fromMSecsSinceEpoch(e.modified).toString("yyyy-MM-dd HH:mm"):stateText(e);p->drawText(date,Qt::AlignVCenter,metrics.elidedText(text,Qt::ElideRight,date.width()));}
    if(o.state&QStyle::State_HasFocus){p->setBrush(Qt::NoBrush);p->setPen(QPen(QColor(ui::SelectedBorder).lighter(135),1,Qt::SolidLine));p->drawRoundedRect(frame.adjusted(4,4,-4,-4),7,7);}p->restore();
}
AssetInspector::AssetInspector(QWidget *parent):QWidget(parent) {
    setObjectName("assetInspector");setMinimumWidth(250);setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Expanding);
    auto *outer=new QVBoxLayout(this);outer->setContentsMargins(0,0,0,0);auto *scroll=new QScrollArea(this);scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);outer->addWidget(scroll);
    auto *body=new QWidget;body->setObjectName("inspectorBody");scroll->setWidget(body);auto *layout=new QVBoxLayout(body);layout->setContentsMargins(inspectorPadding,inspectorTop,inspectorPadding,inspectorPadding);layout->setSpacing(14);
    selection_=label({},body,"inspectorSelection");selection_->setWordWrap(true);selection_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);layout->addWidget(selection_);
    preview_=new Thumbnail(body);auto *previewLayout=new QVBoxLayout(preview_);previewLayout->setContentsMargins(6,6,6,6);open_=tool(preview_,QStringLiteral("maximize"),QStringLiteral("打开完整预览"));open_->setObjectName("inspectorOpenButton");previewLayout->addWidget(open_,0,Qt::AlignTop|Qt::AlignRight);previewLayout->addStretch();layout->addWidget(preview_);
    auto *title=new QHBoxLayout;name_=label(QStringLiteral("素材详情"),body,"inspectorName");name_->setWordWrap(true);name_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);QFont nameFont=name_->font();nameFont.setPixelSize(21);nameFont.setWeight(QFont::DemiBold);name_->setFont(nameFont);title->addWidget(name_,1);favorite_=tool(body,QStringLiteral("star"),QStringLiteral("切换收藏"));menu_=tool(body,QStringLiteral("more-horizontal"),QStringLiteral("素材操作"));favorite_->setObjectName("inspectorFavoriteButton");menu_->setObjectName("inspectorMenuButton");title->addWidget(favorite_);title->addWidget(menu_);layout->addLayout(title);
    auto *chips=new QHBoxLayout;chips->setSpacing(8);format_=label({},body,"formatChip",true);resolution_=label({},body,"metadataChip",true);size_=label({},body,"metadataChip",true);for(auto *chip:{format_,resolution_,size_}){chip->setMargin(5);chip->setWordWrap(true);chip->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Preferred);chips->addWidget(chip);}chips->addStretch();layout->addLayout(chips);
    auto *fields=new QGridLayout;fields->setHorizontalSpacing(12);fields->setVerticalSpacing(0);fields->setColumnMinimumWidth(0,propertyLabelWidth);fields->setColumnStretch(1,1);
    auto row=[&](int n,const QString &caption,const QString &iconName,QLabel *value){auto *key=new QWidget(body);key->setFixedWidth(propertyLabelWidth);key->setMinimumHeight(propertyRowHeight);value->setMinimumHeight(propertyRowHeight);auto *line=new QHBoxLayout(key);line->setContentsMargins(0,0,0,0);line->setSpacing(8);auto *glyph=new MetadataGlyph(iconName,key);line->addWidget(glyph);line->addWidget(label(caption,key,"secondaryLabel"));line->addStretch();fields->addWidget(key,n,0,Qt::AlignVCenter);fields->addWidget(value,n,1);};
    modified_=label({},body);modified_->setWordWrap(true);modified_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);path_=new PathLabel(body);path_->setObjectName("inspectorPath");path_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);state_=label({},body);state_->setWordWrap(true);state_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    row(0,QStringLiteral("修改时间"),QStringLiteral("calendar"),modified_);row(1,QStringLiteral("文件路径"),QStringLiteral("file"),path_);copy_=tool(body,QStringLiteral("copy"),QStringLiteral("复制文件路径"));copy_->setObjectName("inspectorCopyButton");fields->addWidget(copy_,1,2,Qt::AlignTop);row(2,QStringLiteral("读取状态"),QStringLiteral("info"),state_);layout->addLayout(fields);
    auto *separator=new QFrame(body);separator->setFrameShape(QFrame::HLine);detailsDivider_=separator;layout->addWidget(separator);
    detailsHeading_=label(QStringLiteral("文件信息"),body,"sectionLabel");layout->addWidget(detailsHeading_);
    details_=new ContentTextEdit(body);details_->setObjectName("detailsPanel");details_->setReadOnly(true);details_->setFrameShape(QFrame::NoFrame);details_->setStyleSheet("QTextEdit { background: transparent; border: none; padding: 0; font-size: 14px; }");details_->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);layout->addWidget(details_);layout->addStretch();
    connect(open_,&QToolButton::clicked,this,&AssetInspector::requestOpen);connect(favorite_,&QToolButton::clicked,this,&AssetInspector::requestFavorite);connect(copy_,&QToolButton::clicked,this,&AssetInspector::requestCopy);connect(menu_,&QToolButton::clicked,this,&AssetInspector::requestMenu);setEntry(nullptr,{},0);
}
void AssetInspector::refreshIcons() {
    if(open_)open_->setIcon(ui::icon(QStringLiteral("maximize"),QColor(ui::TextSecondary)));
    if (favorite_) favorite_->setIcon(ui::icon(favoriteState_ ? u"star-filled" : u"star",
        QColor(favoriteState_ ? ui::FavoriteColor : ui::TextSecondary)));
    if(copy_)copy_->setIcon(ui::icon(QStringLiteral("copy"),QColor(ui::TextSecondary)));
    if(menu_)menu_->setIcon(ui::icon(QStringLiteral("more-horizontal"),QColor(ui::TextSecondary)));
}
void AssetInspector::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if(event->type()==QEvent::PaletteChange||event->type()==QEvent::ApplicationPaletteChange){refreshIcons();update();}
}
void AssetInspector::setEntry(const Entry *entry,const QPixmap &thumbnail,int selectedCount,bool libraryView) {
    favorite_->setVisible(libraryView);
    detailsDivider_->setVisible(entry || libraryView);
    detailsHeading_->setVisible(entry || libraryView);
    details_->setVisible(entry || libraryView);
    for(auto *button:{open_,favorite_,copy_,menu_})button->setEnabled(entry!=nullptr);
    for(auto *chip:{format_,resolution_,size_})chip->setVisible(entry!=nullptr);
    auto *preview=static_cast<Thumbnail*>(preview_);preview->image=thumbnail;preview->placeholder=entry?stateText(*entry):QStringLiteral("选择素材查看预览");preview->update();
    selection_->setText(selectedCount>1?QString("已选择 %1 项 · 显示首项信息").arg(selectedCount):QString());selection_->setVisible(selectedCount>1);
    favoriteState_=entry&&entry->favorite;refreshIcons();
    if(!entry){name_->setText(QStringLiteral("素材详情"));for(auto *value:{format_,resolution_,size_,modified_,path_,state_})value->clear();static_cast<ContentTextEdit*>(details_)->setContent(libraryView ? QStringLiteral("选择素材查看完整路径与信息。\n\n先添加素材文件夹。目录仅建立索引，不搬动原文件。\n\n分辨率随后台读取逐步更新；可暂停后台读取。") : QString());return;}
    const auto &e=*entry;name_->setText(QFileInfo(entryDisplayPath(e)).fileName());name_->setToolTip(entryDisplayPath(e));format_->setText(e.format.toUpper());resolution_->setText(dimensions(e));size_->setText(humanSize(e.size));modified_->setText(QDateTime::fromMSecsSinceEpoch(e.modified).toString("yyyy-MM-dd HH:mm"));path_->setText(entryDisplayPath(e));path_->setToolTip(entryDisplayPath(e));state_->setText(stateText(e));favorite_->setToolTip(e.favorite?QStringLiteral("取消收藏"):QStringLiteral("添加收藏"));
    favorite_->setToolTip(QString(e.favorite?"取消收藏所选 %1 项":"收藏所选 %1 项").arg(selectedCount));
    copy_->setToolTip(QString("复制所选 %1 项的路径").arg(selectedCount));
    static_cast<ContentTextEdit*>(details_)->setContent(QString("通道：%1\n\n颜色处理\n%2%3").arg(e.channels).arg(e.color.isEmpty()?QString("尚未读取"):e.color,e.error.isEmpty()?QString():QString("\n\n读取详情\n")+e.error));
}
}
